#pragma once
// Interfacce degli effetti integrati di BACKQUALIZER (incluso da AuditionEffects.h)

namespace AuditionFx
{
    //==============================================================================
    class WiderEditor : public EditorBase
    {
    public:
        explicit WiderEditor (StereoWider& w) : EditorBase (w, 920, 388), p (w)
        {
            rows = { &knob (*w.width, "Larghezza"), &knob (*w.bassFreq, "Bassi in mono sotto"),
                     &knob (*w.outGain, "Uscita") };
            rows[1]->setTooltip ("Sotto questa frequenza i bassi restano al centro. Vale solo con Bassi in mono acceso.");
            rows[2]->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            EditorArt::setBig (*rows[0]);
            monoBtn = &toggle (*w.bassMono, "Bassi in mono");
            monoBtn->setTooltip ("Consigliato: tiene compatti i bassi.");
            monoBtn->setTitle ("Bassi in mono (consigliato: tiene compatti i bassi)");
            rows[0]->setTooltip (juce::String (u8"100% = invariato, 0% = mono, oltre 100% = pi\u00f9 largo"));
            addAndMakeVisible (scope);
            resized();
        }
        void refresh() override { rows[1]->setEnabled (p.bassMono->get()); }
        bool scopeLive() override { return scope.lit || scope.hasSignal(); }
        void resized() override
        {
            sections.clear();
            auto r = getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (EditorArt::margin);
            const auto left = r.removeFromLeft (r.getHeight());
            showDisplay (left, DisplayKind::scope);
            scope.setBounds (left);   // sopra al display comune: stessa zona, stessi ridisegni
            r.removeFromLeft (EditorArt::gap);
            corr = r.removeFromBottom (92);
            r.removeFromBottom (4);
            slabArea = r;
            auto in = r.reduced (14, 12);
            const int w = in.getWidth() / 3, base = in.getBottom() - 14;
            auto put = [&] (int i, int colN, int d) { auto& s = *rows[(size_t) i]; placeKnob (s, EditorArt::knobCell (s, in.getX() + w * colN + w / 2, base, d, w - 10)); };
            put (1, 0, 104); put (0, 1, 152); put (2, 2, 104);
            // l'interruttore sta sopra alla manopola che comanda
            monoBtn->setBounds (Rectangle<int> (w, 34).withCentre ({ in.getX() + w / 2, base - 104 - 18 - 28 }));
            meter = corr.toFloat().reduced (3.0f, 0.0f).withTop ((float) corr.getY() + 46.0f).withHeight (12.0f);
        }
        void paintExtra (Graphics& g) override
        {
            if (! g.clipRegionIntersects (corr)) return;
            // correlazione: -1 (fase invertita) ... 0 (molto largo) ... +1 (mono)
            const float c = jlimit (-1.0f, 1.0f, p.meterA.load());
            const float pc = glide (meter, (c + 1.0f) * 0.5f);
            const bool bad = c < -0.005f;
            const auto tint = bad ? Palette::danger : EditorArt::measure();
            const auto head = Rectangle<float> (meter.getX(), (float) corr.getY() + 10.0f, meter.getWidth(), 26.0f);
            g.setColour (Palette::text); g.setFont (EditorArt::titleFont());
            g.drawText ("Correlazione", head, Justification::centredLeft);
            if (bad)
            {
                g.setColour (Palette::danger.brighter (0.4f)); g.setFont (uiFont (13.0f));
                g.drawText ("Fase invertita: riduci la larghezza", head, Justification::centred);
            }
            g.setColour (bad ? Palette::danger.brighter (0.4f) : EditorArt::measureLight()); g.setFont (numberFont (22.0f, true));
            g.drawText ((c > 0.005f ? "+" : "") + String (std::abs (c) < 0.005f ? 0.0f : c, 2), head, Justification::centredRight);

            // canale continuo, luce dal centro al valore, cursore tondo
            PluginLook::solidBar (g, meter, 0.0f, 0.0f, 0.0f, true, false);
            const float x = meter.getX() + 6.0f + pc * (meter.getWidth() - 12.0f), mid = meter.getCentreX();
            const auto inner = meter.reduced (0.0f, 1.0f);
            if (std::abs (x - mid) > 1.0f)
            {
                g.setGradientFill (ColourGradient (tint.withAlpha (0.10f), mid, 0, tint.withAlpha (0.95f), x, 0, false));
                g.fillRect (Rectangle<float>::leftTopRightBottom (jmin (mid, x), inner.getY(), jmax (mid, x), inner.getBottom()));
            }
            g.setColour (Colours::white.withAlpha (0.30f)); g.fillRect (mid - 0.5f, meter.getY(), 1.0f, meter.getHeight());
            g.setColour (tint.withAlpha (0.45f * glow())); g.fillEllipse (Rectangle<float> (23.0f, 23.0f).withCentre ({ x, meter.getCentreY() }));
            g.setColour (Colour (0xff0f0d0d)); g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre ({ x, meter.getCentreY() }));
            g.setColour (tint); g.fillEllipse (Rectangle<float> (12.0f, 12.0f).withCentre ({ x, meter.getCentreY() }));
            g.setColour (Colours::white); g.fillEllipse (Rectangle<float> (5.0f, 5.0f).withCentre ({ x, meter.getCentreY() }));

            const auto low = Rectangle<float> (meter.getX(), meter.getBottom() + 9.0f, meter.getWidth(), 16.0f);
            const auto dim = Palette::textDim, num = Palette::text.withAlpha (0.85f);
            EditorArt::mixedLine (g, low, { { "-1 ", true, num }, { " fase invertita", false, dim } }, Justification::centredLeft, 12.5f);
            EditorArt::mixedLine (g, low, { { "0 ", true, num }, { " largo", false, dim } }, Justification::centred, 12.5f);
            EditorArt::mixedLine (g, low, { { "+1 ", true, num }, { " mono", false, dim } }, Justification::centredRight, 12.5f);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 100.0f);   // due decimali, come il numero scritto
            if (v != last) { last = v; repaint (corr); }
            const float gl = std::round (glow() * 24.0f);   // l'alone del cursore si spegne con l'audio
            if (gl != lastGlow) { lastGlow = gl; repaint (meter.expanded (8.0f).getSmallestIntegerContainer()); }
        }
    private:
        float lastGlow = 0.0f;
        /** Vettorscopio a fosfori: ogni campione lascia un punto di luce che sfuma (mono = linea verticale, largo = nuvola che si apre).
            La luce si accumula in un'immagine piccola riutilizzata: niente migliaia di cerchi per fotogramma. */
        struct Scope : public Component
        {
            explicit Scope (WiderEditor& e) : ed (e) { setInterceptsMouseClicks (false, false); setOpaque (true); }
            void resized() override
            {
                side = jmax (8, jmin (getWidth(), getHeight()));
                light.assign ((size_t) (side * side), 0.0f);
                cloud = Image (Image::ARGB, side, side, true);
                lit = false;
            }
            void paint (Graphics& g) override
            {
                ed.ensureBackdrop (g);
                const auto r = getLocalBounds().toFloat();
                const auto c = r.getCentre();
                const float rad = jmin (r.getWidth(), r.getHeight()) * 0.43f;
                face.draw (g, getLocalBounds(), 0.0, 0.0, ed.backdrop, ed.backdropScale, [&] (Graphics& ig)
                {
                    ed.drawBackdropFor (ig, *this);   // sotto gli angoli tondi: il fondo della finestra
                    paintFace (ig, r, c, rad);
                });
                accumulate (rad);
                if (lit) g.drawImageAt (cloud, (getWidth() - side) / 2, (getHeight() - side) / 2);
            }
            static void paintFace (Graphics& g, Rectangle<float> r, Point<float> c, float rad)
            {
                PluginLook::panelBox (g, r);
                const auto disc = Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (c);
                g.setGradientFill (ColourGradient (Colour (0xff1f1c1c), c.x, c.y, Colour (0xff0d0c0c), c.x + rad, c.y, true));
                g.fillEllipse (disc);
                g.setColour (Palette::outline); g.drawEllipse (disc, 1.3f);
                const float d = rad * 0.7071f;
                g.setColour (Palette::outline.withAlpha (0.55f));
                g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d);
                g.drawLine (c.x + d, c.y - d, c.x - d, c.y + d);
                g.setColour (Palette::textDim.withAlpha (0.45f));
                g.drawLine (c.x, c.y - rad, c.x, c.y + rad);
                g.setFont (EditorArt::titleFont (14.0f));
                g.setColour (Palette::text.withAlpha (0.85f));
                g.drawText ("L", Rectangle<float> (20.0f, 18.0f).withCentre ({ c.x - d - 13.0f, c.y - d - 13.0f }), Justification::centred);
                g.drawText ("R", Rectangle<float> (20.0f, 18.0f).withCentre ({ c.x + d + 13.0f, c.y - d - 13.0f }), Justification::centred);
                g.setColour (Palette::textDim); g.setFont (uiFont (12.5f));
                g.drawText ("Mono", Rectangle<float> (50.0f, 15.0f).withCentre ({ c.x, c.y - rad - 10.0f }), Justification::centred);
            }
            bool hasSignal() const
            {
                auto* an = ed.fx.analysis.load (std::memory_order_acquire);
                if (an == nullptr) return false;
                constexpr uint32 N = EffectBase::Analysis::N;
                const uint32 pos = an->pos.load (std::memory_order_acquire);
                if (pos == lastPos) return false;
                for (uint32 i = 1; i <= 2048; ++i) if (std::abs (an->outL[(pos - i) & (N - 1)]) + std::abs (an->outR[(pos - i) & (N - 1)]) > 1.0e-5f) return true;
                return false;
            }
            void accumulate (float rad)
            {
                const double now = Time::getMillisecondCounterHiRes() * 0.001;
                const float dt = jlimit (0.0f, 0.1f, (float) (now - lastTime));
                lastTime = now;
                auto* an = ed.fx.analysis.load (std::memory_order_acquire);
                constexpr uint32 N = EffectBase::Analysis::N;
                const uint32 pos = an != nullptr ? an->pos.load (std::memory_order_acquire) : lastPos;
                const int fresh = hasSignal() ? (int) jmin ((uint32) 2048, pos - lastPos) : 0;   // silenzio: nessun punto acceso al centro
                lastPos = pos;
                if (fresh == 0 && ! lit) return;
                const float keep = std::exp (-dt / 0.11f);
                if (fresh > 0)
                {
                    float pk = 1.0e-4f;
                    for (int i = 0; i < fresh; ++i) { const uint32 k = (pos - (uint32) fresh + (uint32) i) & (N - 1); pk = jmax (pk, std::hypot (an->outL[k], an->outR[k])); }
                    scale += ((0.95f / pk) - scale) * (pk * scale > 1.0f ? 1.0f : 0.05f);
                    scale = jlimit (0.7f, 60.0f, scale);
                }
                for (auto& v : light) v *= keep;
                // il livello di ogni punto non dipende da quanti campioni arrivano per fotogramma
                const float gain = 0.34f * jlimit (0.4f, 3.0f, 800.0f / (float) jmax (1, fresh)), mid = (float) side * 0.5f;
                for (int i = 0; i < fresh; ++i)
                {
                    const uint32 k = (pos - (uint32) fresh + (uint32) i) & (N - 1);
                    const float l = an->outL[k] * scale, rr = an->outR[k] * scale;
                    const float x = mid + (rr - l) * 0.7071f * rad - 0.5f, y = mid - (l + rr) * 0.7071f * rad - 0.5f;
                    const int xi = (int) std::floor (x), yi = (int) std::floor (y);
                    if (xi < 1 || yi < 1 || xi > side - 3 || yi > side - 3) continue;
                    const float tx = x - (float) xi, ty = y - (float) yi;
                    // punto morbido di 4 x 4 pixel (B-spline): nessuno scatto tra un pixel e l'altro
                    auto spline = [] (float t, float* w) { const float u = 1.0f - t; w[0] = u * u * u / 6.0f; w[3] = t * t * t / 6.0f; w[1] = 2.0f / 3.0f - t * t * (1.0f - t * 0.5f); w[2] = 1.0f - w[0] - w[1] - w[3]; };
                    float wx[4], wy[4];
                    spline (tx, wx); spline (ty, wy);
                    for (int b = 0; b < 4; ++b)
                    {
                        float* row = light.data() + (yi - 1 + b) * side + xi - 1;
                        for (int a = 0; a < 4; ++a) row[a] += gain * wx[a] * wy[b];
                    }
                }
                // luce -> colore: viola (e' una misura), quasi bianco dove i punti si sommano
                static const std::array<PixelARGB, 256> lut = []
                {
                    std::array<PixelARGB, 256> t;
                    for (int i = 0; i < 256; ++i)
                    {
                        const float v = (float) i / 255.0f;
                        const auto col = v < 0.5f ? Colour (0xffbe6e7b).interpolatedWith (EditorArt::measureLight(), v * 2.0f) : EditorArt::measureLight().interpolatedWith (Colours::white, (v - 0.5f) * 1.6f);
                        t[(size_t) i] = col.withAlpha (jmin (1.0f, 1.25f * std::pow (v, 0.75f))).getPixelARGB();
                    }
                    t[0] = PixelARGB (0, 0, 0, 0);
                    return t;
                }();
                float top = 0.0f;
                {
                    Image::BitmapData bd (cloud, Image::BitmapData::writeOnly);
                    for (int y = 0; y < side; ++y)
                    {
                        const float* src = light.data() + y * side;
                        auto* dst = reinterpret_cast<PixelARGB*> (bd.getLinePointer (y));
                        for (int x = 0; x < side; ++x)
                        {
                            const float v = src[x];
                            top = jmax (top, v);
                            dst[x] = lut[(size_t) (int) (255.0f * v / (v + 0.55f))];   // compressione morbida: non si brucia mai
                        }
                    }
                }
                lit = top > 0.004f;
            }
            WiderEditor& ed;
            EditorArt::PlotCache face;
            std::vector<float> light;
            Image cloud;
            int side = 8;
            bool lit = false;
            float scale = 1.0f;
            uint32 lastPos = 0;
            double lastTime = 0.0;
        };
        StereoWider& p;
        Scope scope { *this };
        std::vector<Slider*> rows;
        ToggleButton* monoBtn = nullptr;
        Rectangle<int> corr;
        Rectangle<float> meter;
        float last = std::numeric_limits<float>::quiet_NaN();
    };

    //==============================================================================
    class MultibandEditor : public EditorBase
    {
    public:
        explicit MultibandEditor (MultibandCompressor& m) : EditorBase (m, 1000, 752), p (m)
        {
            xl = &knob (*m.xLow, "Incrocio bassi/medi");
            xh = &knob (*m.xHigh, "Incrocio medi/alti");
            out = &knob (*m.outGain, "Uscita");
            xl->setTooltip ("Dove finiscono i bassi e iniziano i medi. Puoi anche trascinare la linea sul grafico.");
            xh->setTooltip ("Dove finiscono i medi e iniziano gli alti. Puoi anche trascinare la linea sul grafico.");
            out->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            kn = &knob (*m.knee, "Ginocchio (knee)");
            la = &knob (*m.lookahead, "Look-ahead");
            kn->setTooltip (juce::String (u8"0 = compressione netta; valori alti = la compressione entra gradualmente attorno alla soglia (pi\u00f9 naturale)"));
            la->setTooltip ("Il compressore 'vede' i picchi in anticipo e li prende senza farli passare.\nAggiunge lo stesso ritardo all'audio (0 = nessun ritardo).");
            const char* names[] = { "Bassi", "Medi", "Alti" };
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
            {
                auto& b = m.band[k];
                col[k].title = names[k];
                col[k].byp = &toggle (*b.bypass, "Escludi");
                col[k].k = { &knob (*b.threshold, "Soglia"), &knob (*b.ratio, "Rapporto"), &knob (*b.attack, "Attacco"),
                             &knob (*b.release, "Rilascio"), &knob (*b.gain, "Guadagno") };
                EditorArt::setBig (*col[k].k[0]); EditorArt::setBig (*col[k].k[1]);
                col[k].byp->setTooltip ("Lascia passare questa banda senza comprimerla e senza guadagno.");
                col[k].k[0]->setTooltip (juce::String (u8"Livello da cui questa banda inizia a essere compressa. Abbassala per comprimere di pi\u00f9."));
                col[k].k[1]->setTooltip (juce::String (u8"Quanto stringe sopra la soglia: con 3:1, 3 dB in pi\u00f9 all'ingresso diventano 1 dB in uscita."));
                col[k].k[2]->setTooltip (juce::String (u8"Quanto in fretta abbassa quando la banda supera la soglia. Pi\u00f9 lungo = lascia passare i colpi."));
                col[k].k[3]->setTooltip ("Quanto in fretta la banda torna al volume normale. Se senti il volume pompare, allungalo.");
                col[k].k[4]->setTooltip ("Volume di questa banda dopo la compressione. Alzalo o abbassalo per bilanciare bassi, medi e alti.");
            }
            setSpectrumScale (0.0f, -72.0f);   // le soglie arrivano fino a 0 dB
            graphKeys.push_back ({ Colours::white, "Guadagno delle bande" });
            // come FabFilter Pro-MB: si lavora direttamente sullo spettro
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                const float xs[] = { xOf (p.xLow->get()), xOf (p.xHigh->get()) };
                float prev = r.getX();
                for (int k = 0; k < 3; ++k)
                {
                    const float next = k < 2 ? xs[k] : r.getRight();
                    auto band = Rectangle<float>::leftTopRightBottom (prev, r.getY(), next, r.getBottom());
                    const bool off = p.band[k].bypass->get();
                    if (k == selBand || k == hoverBand)
                    {
                        g.setGradientFill (ColourGradient (Palette::accent.withAlpha (k == selBand ? 0.16f : 0.08f), 0, r.getY(), Palette::accent.withAlpha (0.0f), 0, r.getBottom(), false));
                        g.fillRect (band);
                    }
                    if (off) { g.setColour (Colours::black.withAlpha (0.45f)); g.fillRect (band); }
                    prev = next;
                }
            };
            displayOverlayTop = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                using namespace Palette;
                const float xs[] = { xOf (p.xLow->get()), xOf (p.xHigh->get()) };
                const char* names[] = { "Bassi", "Medi", "Alti" };
                const float gr[] = { p.meterA.load(), p.meterB.load(), p.meterC.load() };
                auto yOfDb = [this, r] (float db) { return r.getY() + r.getHeight() * jlimit (0.0f, 1.0f, (specTop - db) / (specTop - specBottom)); };
                // curva di risposta dinamica (guadagno della banda + riduzione in tempo reale), morbida agli incroci
                const float zeroY = r.getY() + r.getHeight() * 0.58f, span = r.getHeight() * 0.22f;
                const double grNow = Time::getMillisecondCounterHiRes();
                const float grK = 1.0f - std::pow (0.75f, (float) jlimit (0.0, 20.0, (grNow - grAt) * 0.06));   // 0,25 a fotogramma a 60 al secondo
                grAt = grNow;
                for (int k = 0; k < 3; ++k)
                {
                    const float target = p.band[k].bypass->get() ? 0.0f : p.band[k].gain->get() + gr[k];
                    grSmooth[k] += (target - grSmooth[k]) * grK;
                }
                Path resp, fill;
                for (float x = r.getX(); x < r.getRight() + 5.0f; x += 5.0f)   // curva molto dolce: un punto ogni 5 pixel basta
                {
                    const float f = hzOfXCached (x, r);
                    const float w0 = 1.0f / (1.0f + std::pow (f / p.xLow->get(), 4.0f));
                    const float w2 = 1.0f / (1.0f + std::pow (p.xHigh->get() / f, 4.0f));
                    const float w1 = jmax (0.0f, 1.0f - w0 - w2);
                    const float db = w0 * grSmooth[0] + w1 * grSmooth[1] + w2 * grSmooth[2];
                    const float y = zeroY - jlimit (-1.0f, 1.0f, db / 18.0f) * span;
                    if (x == r.getX()) { resp.startNewSubPath (x, y); fill.startNewSubPath (x, zeroY); }
                    resp.lineTo (x, y); fill.lineTo (x, y);
                }
                fill.lineTo (r.getRight(), zeroY); fill.closeSubPath();
                g.setColour (textDim.withAlpha (0.35f));
                g.drawHorizontalLine ((int) zeroY, r.getX(), r.getRight());
                // bianca come le curve di guadagno di Pulisci voce ed Equilibrio tonale: il viola e' lo spettro
                g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.16f), 0, zeroY, Colours::white.withAlpha (0.05f), 0, zeroY + span, false));
                g.fillPath (fill);
                // quanto sta lavorando il compressore: misura, quindi viola
                g.setColour (Colours::white.withAlpha (0.16f * glow())); g.strokePath (resp, PathStrokeType (7.0f, PathStrokeType::curved, PathStrokeType::rounded));
                g.setColour (Colours::white.withAlpha (0.9f)); g.strokePath (resp, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
                // incroci trascinabili: linea continua, presa al centro, targhetta con la frequenza in alto (fuori dalla banda di mezzo)
                Rectangle<float> tags[2];
                const float lineH = r.getHeight();
                const Font tagFont (numberFont (12.5f, true));
                for (int i = 0; i < 2; ++i)
                {
                    const bool hot = hoverX == i || dragKind == 1 + i;
                    g.setColour (accent.withAlpha (hot ? 0.30f : 0.12f)); g.fillRect (xs[i] - 3.5f, r.getY(), 7.0f, lineH);
                    g.setColour (hot ? Colours::white : accentLight); g.fillRect (xs[i] - 0.75f, r.getY(), 1.5f, lineH);
                    const auto grip = Rectangle<float> (8.0f, 30.0f).withCentre ({ xs[i], r.getCentreY() });
                    g.setColour (hot ? Colours::white : accent); g.fillRoundedRectangle (grip, 4.0f);
                    g.setColour (Colour (0xaa16080b)); g.fillRoundedRectangle (grip.withSizeKeepingCentre (2.0f, 14.0f), 1.0f);
                    const float hz = i == 0 ? p.xLow->get() : p.xHigh->get();
                    const String t = hz >= 1000.0f ? String (hz / 1000.0f, 1) + " kHz" : String (roundToInt (hz)) + " Hz";
                    const float tw = GlyphArrangement::getStringWidth (tagFont, t) + 16.0f;
                    tags[i] = Rectangle<float> (i == 0 ? xs[i] - tw - 7.0f : xs[i] + 7.0f, r.getY() + 8.0f, tw, 20.0f);
                    g.setColour (Colour (0xe0151213)); g.fillRoundedRectangle (tags[i], 10.0f);
                    g.setColour (accent.withAlpha (hot ? 1.0f : 0.6f)); g.drawRoundedRectangle (tags[i].reduced (0.5f), 10.0f, 1.0f);
                    g.setColour (hot ? Colours::white : accentLight); g.setFont (tagFont);
                    g.drawText (t, tags[i], Justification::centred, false);
                }
                // soglie: linea continua e maniglia al centro di ogni banda, nella tinta chiara dell'arancio (le regola chi usa)
                const Colour thr (0xfff8a8b5);
                const Font nameFont (EditorArt::titleFont (14.0f));
                float prev = r.getX();
                for (int k = 0; k < 3; ++k)
                {
                    const float next = k < 2 ? xs[k] : r.getRight();
                    const float y = yOfDb (p.band[k].threshold->get());
                    const bool hot = k == hoverBand || (dragKind == 3 && dragBand == k), off = p.band[k].bypass->get();
                    const auto c = (hot ? Colours::white : thr).withAlpha (off ? 0.3f : 0.9f);
                    const auto line = Rectangle<float>::leftTopRightBottom (prev + 6.0f, y - 0.75f, next - 6.0f, y + 0.75f);
                    if (hot) { g.setColour (thr.withAlpha (0.18f)); g.fillRoundedRectangle (line.expanded (0.0f, 2.5f), 3.0f); }
                    g.setColour (c); g.fillRoundedRectangle (line, 0.75f);
                    const auto hc = Point<float> ((prev + next) * 0.5f, y);
                    if (hot) { g.setColour (thr.withAlpha (0.30f)); g.fillEllipse (Rectangle<float> (28.0f, 28.0f).withCentre (hc)); }
                    const auto ball = Rectangle<float> (16.0f, 16.0f).withCentre (hc);
                    g.setColour (k == selBand ? accent : Colour (0xff2d292a)); g.fillEllipse (ball);
                    g.setColour (c); g.drawEllipse (ball, 1.6f);
                    const float nl = k == 1 ? prev + 5.0f : prev + (k == 2 ? tags[1].getWidth() + 7.0f : 0.0f), nr = k == 0 ? tags[0].getX() : next - 5.0f;
                    if (nr - nl > 40.0f)
                    {
                        g.setColour (k == selBand ? text : textDim); g.setFont (nameFont);
                        g.drawText (names[k], Rectangle<float>::leftTopRightBottom (nl, r.getY() + 8.0f, nr, r.getY() + 28.0f), Justification::centred, false);
                    }
                    prev = next;
                }
            };
            displayMouse = [this] (int type, const MouseEvent& e, Rectangle<float> r, const std::function<float (float)>& hzOfX, const MouseWheelDetails* w)
            {
                const auto pos = e.position;
                auto xOfHz = [&] (float hz) { return r.getX() + r.getWidth() * std::log (hz / spectrum.lo) / std::log (spectrum.hi / spectrum.lo); };
                const float xs[] = { xOfHz (p.xLow->get()), xOfHz (p.xHigh->get()) };
                auto bandAt = [&] (float x) { return x < xs[0] ? 0 : x < xs[1] ? 1 : 2; };
                auto setP = [] (AudioParameterFloat& prm, float v) { prm.setValueNotifyingHost (prm.convertTo0to1 (prm.getNormalisableRange().snapToLegalValue (v))); };
                if (type == 0 || type == 4)
                {
                    hoverX = -1; hoverBand = -1;
                    if (type == 0)
                    {
                        for (int i = 0; i < 2; ++i) if (std::abs (pos.x - xs[i]) < 7.0f) hoverX = i;
                        if (hoverX < 0) hoverBand = bandAt (pos.x);
                    }
                    setDisplayCursor (hoverX >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::UpDownResizeCursor);
                }
                else if (type == 1)
                {
                    dragKind = 0;
                    for (int i = 0; i < 2; ++i) if (std::abs (pos.x - xs[i]) < 7.0f) dragKind = 1 + i;
                    if (dragKind != 0)
                    {
                        dragParam = dragKind == 1 ? p.xLow : p.xHigh;
                    }
                    else
                    {
                        dragKind = 3; dragBand = bandAt (pos.x); selBand = dragBand;
                        dragParam = e.mods.isCtrlDown() ? p.band[dragBand].gain : p.band[dragBand].threshold;
                        repaint();
                    }
                    dragStart = dragParam->get();
                    dragParam->beginChangeGesture();
                }
                else if (type == 2 && dragParam != nullptr)
                {
                    if (dragKind == 1 || dragKind == 2)
                    {
                        float hz = hzOfX (pos.x);
                        if (dragKind == 1) hz = jmin (hz, p.xHigh->get() / 1.5f); else hz = jmax (hz, p.xLow->get() * 1.5f);
                        setP (*dragParam, hz);
                    }
                    else
                    {
                        const float perPx = dragParam == p.band[dragBand].gain ? 36.0f / r.getHeight() : (specTop - specBottom) / r.getHeight();
                        setP (*dragParam, dragStart - (float) e.getDistanceFromDragStartY() * perPx * (e.mods.isShiftDown() ? 0.25f : 1.0f));
                    }
                }
                else if (type == 3)
                {
                    if (dragParam != nullptr) dragParam->endChangeGesture();
                    dragParam = nullptr; dragKind = 0;
                }
                else if (type == 5)
                {
                    auto& b = *p.band[bandAt (pos.x)].bypass;
                    b.beginChangeGesture(); b.setValueNotifyingHost (b.get() ? 0.0f : 1.0f); b.endChangeGesture();
                }
                else if (type == 6 && w != nullptr)
                {
                    const int k = bandAt (pos.x);
                    auto& prm = e.mods.isCtrlDown() ? *p.band[k].gain : *p.band[k].ratio;
                    const float step = (w->deltaY > 0 ? 1.0f : -1.0f) * (&prm == p.band[k].ratio ? jmax (0.1f, prm.get() * 0.1f) : 0.5f);
                    prm.beginChangeGesture(); setP (prm, prm.get() + step); prm.endChangeGesture();
                }
                repaint (caption);   // la riga sotto lo spettro segue la banda sotto il mouse
            };
            resized();
        }
        void resized() override
        {
            sections.clear();
            auto r = getLocalBounds().withTrimmedTop (headerH).withTrimmedBottom (footerH).reduced (EditorArt::margin);
            constexpr int gap = 12;
            // dal basso: tre bande uguali, comandi generali, riga di aiuto, spettro (prende tutto il resto)
            auto bands = r.removeFromBottom (314);
            r.removeFromBottom (gap);
            auto global = r.removeFromBottom (120);
            r.removeFromBottom (4);
            caption = r.removeFromBottom (22);
            r.removeFromBottom (2);
            showDisplay (r, DisplayKind::spectrum);
            const int w = (bands.getWidth() - gap * (MultibandCompressor::numBands - 1)) / MultibandCompressor::numBands;
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
            {
                auto c = k == MultibandCompressor::numBands - 1 ? bands : bands.removeFromLeft (w);
                bands.removeFromLeft (gap);
                col[k].box = c;
                c = c.reduced (14, 12);
                auto head = c.removeFromTop (32);
                col[k].byp->setBounds (head.removeFromRight (80).translated (3, 0));
                col[k].titleArea = head;
                c.removeFromTop (4);
                col[k].meter = c.removeFromTop (22).toFloat();
                // soglia e rapporto grandi, sotto i tempi e il guadagno
                auto put = [&] (int i, int n, int j, int bottom, int d) { auto& s = *col[k].k[(size_t) i]; const int cw = c.getWidth() / n; placeKnob (s, EditorArt::knobCell (s, c.getX() + cw * j + cw / 2, bottom, d, cw - 6)); };
                const int low = c.getBottom(), high = low - 106;
                put (0, 2, 0, high, 104); put (1, 2, 1, high, 104);
                put (2, 3, 0, low, 78); put (3, 3, 1, low, 78); put (4, 3, 2, low, 78);
            }
            auto in = global.reduced (14, 6);
            int j = 0;
            for (auto* s : { xl, xh, kn, la, out }) { const int cw = in.getWidth() / 5; placeKnob (*s, EditorArt::knobCell (*s, in.getX() + cw * j + cw / 2, in.getBottom(), 88, cw - 8)); ++j; }
        }
        void paintExtra (Graphics& g) override
        {
            const float v[] = { p.meterA.load(), p.meterB.load(), p.meterC.load() };
            for (int k = 0; k < MultibandCompressor::numBands; ++k) if (k != selBand) EditorArt::quiet (g, col[k].box);
            if (selBand >= 0 && selBand < MultibandCompressor::numBands && g.clipRegionIntersects (col[selBand].box))
            {
                // la banda scelta e' l'unica col bordo colorato
                const auto s = col[selBand].box.toFloat();
                g.setGradientFill (ColourGradient (Colour (0xff262324), 0, s.getY(), Colour (0xff181516), 0, s.getBottom(), false));
                g.fillRoundedRectangle (s, 14.0f);
                Sangue::dried (g, s, 4.6f, 14.0f, 0.95f, 3.8f);
                g.setColour (Palette::accent.withAlpha (0.8f)); g.drawRoundedRectangle (s.reduced (0.7f), 13.5f, 1.4f);
            }
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
            {
                if (g.clipRegionIntersects (col[k].titleArea))
                {
                    g.setColour (Palette::text); g.setFont (EditorArt::titleFont (18.0f));
                    g.drawText (col[k].title, col[k].titleArea, Justification::centredLeft);
                }
                EditorArt::reductionLine (g, col[k].meter, v[k], glide (EditorArt::lineBar (col[k].meter), jlimit (0.0f, 1.0f, -v[k] / 24.0f)));
            }
            if (g.clipRegionIntersects (caption))
            {
                // valori della banda sotto il mouse, altrimenti i gesti possibili
                const int k = dragKind == 3 ? dragBand : hoverBand;
                const auto dim = Palette::textDim, num = Palette::accentLight;
                if (k >= 0)
                    EditorArt::mixedLine (g, caption.toFloat(), { { col[k].title + ":  soglia ", false, dim }, { String (p.band[k].threshold->get(), 1) + " dB", true, num },
                                                                  { "    rapporto ", false, dim }, { String (p.band[k].ratio->get(), 1) + ":1", true, num },
                                                                  { "    guadagno ", false, dim }, { String (p.band[k].gain->get(), 1) + " dB", true, num } }, Justification::centred);
                else
                {
                    g.setFont (uiFont (13.0f)); g.setColour (dim);
                    g.drawFittedText ("Trascina: soglia e incroci     Rotella: rapporto     Ctrl + trascina: guadagno     Doppio clic: escludi", caption, Justification::centred, 1, 0.8f);
                }
            }
        }
        void repaintChanged() override
        {
            const float v[] = { p.meterA.load(), p.meterB.load(), p.meterC.load() };
            for (int k = 0; k < MultibandCompressor::numBands; ++k)
                if (const float shown = std::round (v[k] * 20.0f); shown != col[k].last)   // le code sotto 0.05 dB non si vedono
                {
                    col[k].last = shown;
                    repaint (col[k].meter.expanded (4.0f).getSmallestIntegerContainer());
                }
            // la riga di testo segue anche i valori cambiati dalle manopole o dalla rotella
            const int k = dragKind == 3 ? dragBand : hoverBand;
            const std::array<float, 4> now { (float) k, k >= 0 ? p.band[k].threshold->get() : 0.0f, k >= 0 ? p.band[k].ratio->get() : 0.0f, k >= 0 ? p.band[k].gain->get() : 0.0f };
            if (now != captionShown) { captionShown = now; repaint (caption); }
        }
    private:
        MultibandCompressor& p;
        Slider *xl, *xh, *out, *kn, *la;
        int selBand = 1, hoverBand = -1, hoverX = -1, dragKind = 0, dragBand = -1;
        AudioParameterFloat* dragParam = nullptr;
        Rectangle<int> caption;
        std::array<float, 4> captionShown { -2.0f, 0.0f, 0.0f, 0.0f };
        float dragStart = 0.0f, grSmooth[3] {};
        double grAt = 0.0;
        float hzOfXCached (float x, Rectangle<float> r) const { return spectrum.lo * std::pow (spectrum.hi / spectrum.lo, jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth())); }
        struct Col
        {
            String title;
            Rectangle<int> titleArea, box;
            ToggleButton* byp = nullptr;
            std::vector<Slider*> k;
            Rectangle<float> meter;
            float last = std::numeric_limits<float>::quiet_NaN();
        } col[MultibandCompressor::numBands];
    };

    //==============================================================================
    /** Base delle finestre a riquadri: una lastra principale, riquadri secondari quieti e gruppi senza fondo, con titolo, misure con nome e valore, legenda e assi del grafico
        (scritte ferme disegnate una volta sola e tenute in memoria). */
    class PanelEditor : public EditorBase
    {
    public:
        using EditorBase::EditorBase;
    protected:
        static constexpr int gap = 12, pad = 14, titleH = 32, meterH = 36;

        /** Peso di un riquadro: primary = la lastra col bordo colorato (una per finestra), side = fondo piano, bare = solo spazio. */
        enum class Weight { primary, side, bare };
        void beginPanels() { sections.clear(); titles.clear(); quiets.clear(); slabArea = {}; }
        /** Aggiunge un riquadro e restituisce la zona dei comandi al suo interno. */
        Rectangle<int> panel (Rectangle<int> r, const String& title = {}, Weight w = Weight::side)
        {
            if (w == Weight::primary) slabArea = r;
            else if (w == Weight::side) quiets.add (r);
            if (title.isEmpty()) return r.reduced (pad, w == Weight::bare ? 4 : 12);
            titles.push_back ({ r.reduced (pad, 0).withTrimmedTop (9).withHeight (19), title });
            return r.withTrimmedTop (titleH).withTrimmedBottom (12).reduced (pad, 0);
        }
        /** Altezza della cella per una manopola di diametro d. */
        static int cellH (int d) { return roundToInt (std::ceil ((float) (d + PluginLook::captionH) / 0.98f)); }
        static void makeBig (Slider& s) { s.getProperties().set ("bq.big", true); }
        /** Manopola di diametro d appoggiata in basso nella cella: nomi allineati anche tra manopole di misura diversa.
            Il componente e' un po' piu' alto del disegno, cosi' la luce sulla punta dell'anello non viene tagliata. */
        void seat (Slider& s, Rectangle<int> cell, int d)
        {
            const bool big = s.getProperties().contains ("bq.big");
            d = jmin (d, (int) ((float) cell.getWidth() * 0.92f), big ? 156 : 104);
            const int w = roundToInt (std::ceil ((float) d / 0.92f)), extra = roundToInt ((float) d * 0.07f), h = d + PluginLook::captionH;
            placeKnob (s, { cell.getCentreX() - w / 2, cell.getBottom() - h - extra, w, h + 2 * extra });
        }
        /** Celle uguali su tutta la larghezza; il diametro riempie l'altezza se non e' indicato. */
        void fillRow (const std::vector<Slider*>& ks, Rectangle<int> r, int d = 0)
        {
            const int n = (int) ks.size();
            for (int i = 0; i < n; ++i)
            {
                const int x0 = r.getX() + r.getWidth() * i / n, x1 = r.getX() + r.getWidth() * (i + 1) / n;
                seat (*ks[(size_t) i], r.withX (x0).withWidth (x1 - x0), d > 0 ? d : r.getHeight() - PluginLook::captionH - 2);
            }
        }
        /** Grafico dello spettro nel riquadro dato. */
        void showGraph (Rectangle<int> area) { showDisplay (area, DisplayKind::spectrum); }
        /** Fondi dei riquadri secondari e titoli: va chiamata per prima in paintExtra. */
        void paintPanels (Graphics& g) const
        {
            for (auto& q : quiets) EditorArt::quiet (g, q);
            for (auto& t : titles)
                if (g.clipRegionIntersects (t.r))
                {
                    g.setColour (Palette::text); g.setFont (EditorArt::titleFont());
                    g.drawText (t.t, t.r, Justification::centredLeft);
                }
        }
        static void caption (Graphics& g, Rectangle<int> r, const String& t, Justification j = Justification::centredLeft)
        {
            if (! g.clipRegionIntersects (r)) return;
            g.setColour (Palette::text.withAlpha (0.85f)); g.setFont (uiFont (13.0f));
            g.drawText (t, r, j);
        }
        /** La latenza e' gia' scritta nella barra in basso. */
        static String withoutLatency (const String& s)
        {
            const int a = s.indexOf ("Latenza "), b = a < 0 ? -1 : s.indexOf (a, " ms.");
            return b < 0 ? s : s.substring (0, a) + s.substring (b + 4).trimStart();
        }
        /** Testo secondario. */
        static void note (Graphics& g, Rectangle<int> r, const String& t, int lines, Justification j = Justification::topLeft)
        {
            if (! g.clipRegionIntersects (r)) return;
            g.setColour (Palette::textDim); g.setFont (uiFont (13.0f));
            g.drawFittedText (t, r, j, lines, 0.9f);
        }
        static String dbText (float v, bool plus = false)
        {
            if (std::abs (v) < 0.05f) v = 0.0f;
            return (plus && v > 0.0f ? "+" : "") + String (v, 1) + " dB";
        }
        // misura: nome a sinistra, valore a destra, barra continua sotto (r alto meterH)
        static Rectangle<float> barOf (Rectangle<int> r) { return r.toFloat().withTrimmedTop (23.0f).withHeight (11.0f).reduced (2.0f, 0.0f); }
        static Rectangle<int> meterArea (Rectangle<int> r) { return r.expanded (6, 4); }
        static void paintMeter (Graphics& g, Rectangle<int> r, const String& name, const String& value, float lo, float hi)
        {
            if (! g.clipRegionIntersects (meterArea (r))) return;
            const auto head = r.withHeight (18);
            g.setColour (Palette::text.withAlpha (0.85f)); g.setFont (uiFont (13.0f));
            g.drawText (name, head, Justification::centredLeft);
            g.setColour (EditorArt::measureLight()); g.setFont (numberFont (14.0f, true));
            g.drawText (value, head, Justification::centredRight);
            EditorArt::measureBar (g, barOf (r), lo, hi);
        }

        /** Nome di una zona o di una linea del grafico, in alto dentro al disegno (row = riga). */
        static void bandName (Graphics& g, Rectangle<float> r, float x, const String& name, Justification j, int row = 0)
        {
            const Font f (PluginLook::captionFont (false));
            const float w = GlyphArrangement::getStringWidth (f, name) + 6.0f;
            x = j == Justification::centred ? jlimit (r.getX() + 4.0f, jmax (r.getX() + 4.0f, r.getRight() - 4.0f - w), x - w * 0.5f) : x;
            if (j != Justification::centred && x + w > r.getRight()) x -= w + 14.0f;   // a destra non ci sta: dall'altro lato della linea
            g.setColour (Palette::accentLight); g.setFont (f);
            g.drawText (name, Rectangle<float> (x, r.getY() + 6.0f + 18.0f * (float) row, w, 18.0f), j, false);
        }
        /** Zona di frequenze evidenziata, con il nome in alto. */
        static void paintBand (Graphics& g, Rectangle<float> r, float x0, float x1, const String& name, bool leftEdge = true)
        {
            // la banda puo' uscire dal grafico (sotto i 20 Hz o oltre il limite in alto)
            leftEdge = leftEdge && x0 > r.getX();
            x0 = jlimit (r.getX(), r.getRight(), x0); x1 = jlimit (x0, r.getRight(), x1);
            const auto band = Rectangle<float>::leftTopRightBottom (x0, r.getY(), x1, r.getBottom());
            g.setGradientFill (ColourGradient (Palette::accent.withAlpha (0.24f), 0, r.getY(), Palette::accent.withAlpha (0.05f), 0, r.getBottom(), false));
            g.fillRect (band);
            g.setColour (Palette::accent.withAlpha (0.8f));
            if (leftEdge) g.fillRect (Rectangle<float> (x0 - 0.75f, r.getY(), 1.5f, r.getHeight()));
            g.fillRect (Rectangle<float> (x1 - 0.75f, r.getY(), 1.5f, r.getHeight()));
            bandName (g, r, band.getCentreX(), name, Justification::centred);
        }
    private:
        Array<Rectangle<int>> quiets;
        struct Title { Rectangle<int> r; String t; };
        std::vector<Title> titles;
    };

    //==============================================================================
    class DeEsserEditor : public PanelEditor
    {
    public:
        explicit DeEsserEditor (DeEsser& d) : PanelEditor (d, 1134, 417), p (d)
        {
            detectBox = &combo (*d.detect);
            modeBox = &combo (*d.mode);
            rows = { &knob (*d.freq, "Inizio banda"), &knob (*d.freqHi, "Fine banda"),
                     &knob (*d.sens, juce::String (u8"Sensibilit\u00e0")), &knob (*d.threshold, "Soglia (classica)"),
                     &knob (*d.range, "Riduzione massima") };
            makeBig (*rows[2]); makeBig (*rows[4]);
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                paintBand (g, r, xOf (p.freq->get()), xOf (jmax (p.freq->get() * 1.01f, p.freqHi->get())), "Sibilanti");
            };
            listenBtn = &toggle (*d.listen, "Ascolta cosa viene tolto");
            listenBtn->setTooltip (juce::String (u8"Fa sentire solo quello che viene tolto: muovi inizio e fine banda finch\u00e9 senti solo le \"s\", poi spegnilo."));
            rows[4]->setTooltip (juce::String (u8"Di quanto pu\u00f2 abbassare al massimo una \"s\". Alzala se le \"s\" danno ancora fastidio, abbassala se la voce perde chiarezza."));
            listenBtn->getProperties().set ("bq.left", true);
            detectBox->setTooltip ("Intelligente: interviene quando le \"s\" dominano sul resto della voce,\n"
                                   "qualunque sia il volume (sussurro o urlo): non serve regolare la soglia.\n"
                                   "Classico: interviene quando la banda supera una soglia fissa in dB.");
            modeBox->setTooltip (juce::String (u8"Solo sibilanti: abbassa solo la banda scelta, il resto della voce resta identico.\n"
                                 u8"Tutto il segnale: abbassa tutta la voce durante le \"s\" (pi\u00f9 naturale su alcune voci)."));
            rows[0]->setTooltip ("Da dove partono le sibilanti: voce maschile circa 4-6 kHz, femminile circa 5-8 kHz");
            rows[1]->setTooltip (juce::String (u8"Fin dove arrivano: lasciando fuori le frequenze pi\u00f9 alte resta l'\"aria\" della voce"));
            rows[2]->setTooltip (juce::String (u8"Solo per il rilevamento intelligente: pi\u00f9 alta = interviene anche su \"s\" leggere"));
            rows[3]->setTooltip ("Solo per il rilevamento classico");
            resized();
        }
        void resized() override
        {
            beginPanels();
            auto r = content();
            showGraph (r.removeFromLeft (440));
            r.removeFromLeft (gap);
            auto a = panel (r.removeFromTop (62), {}, Weight::bare);
            auto half = a.removeFromLeft ((a.getWidth() - pad) / 2);
            a.removeFromLeft (pad);
            detectLabel = half.removeFromTop (20); detectBox->setBounds (half.removeFromBottom (32));
            modeLabel = a.removeFromTop (20); modeBox->setBounds (a.removeFromBottom (32));
            r.removeFromTop (gap);
            auto k = r.removeFromTop (titleH + cellH (124) + 12);
            fillRow ({ rows[0], rows[1] }, panel (k.removeFromLeft (240), "Banda"), 104);
            k.removeFromLeft (gap);
            auto z = panel (k, "Intervento", Weight::primary);
            const int side = (z.getWidth() - 112) / 2;
            seat (*rows[2], z.removeFromLeft (side), 124);
            seat (*rows[3], z.removeFromLeft (112), 104);
            seat (*rows[4], z, 124);
            r.removeFromTop (gap);
            auto m = panel (r, {}, Weight::bare);
            auto mr = m.removeFromTop (meterH);
            meter = mr.removeFromLeft ((mr.getWidth() - 24) / 2);
            mr.removeFromLeft (24);
            activity = mr;
            listenBtn->setBounds (m.removeFromBottom (32).withWidth (420).translated (-3, 0));
        }
        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            caption (g, detectLabel, "Rilevamento");
            caption (g, modeLabel, "Modo");
            const float gr = p.meterA.load(), fr = glide (barOf (meter), jlimit (0.0f, 1.0f, -gr / 24.0f));
            paintMeter (g, meter, "Riduzione", dbText (gr), 1.0f - fr, 1.0f);
            // quanto le sibilanti superano la soglia (da -12 a +12 dB, soglia al centro)
            const float a = jlimit (-12.0f, 12.0f, p.meterB.load());
            const auto bar = barOf (activity);
            const float pa = glide (bar, (a + 12.0f) / 24.0f);
            paintMeter (g, activity, "Sibilanti rispetto alla soglia", dbText (a, true), jmin (0.5f, pa), jmax (0.5f, pa));
            g.setColour (Palette::text);
            g.fillRoundedRectangle (Rectangle<float> (2.0f, bar.getHeight() + 6.0f).withCentre (bar.getCentre()), 1.0f);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 20.0f), a = std::round (p.meterB.load() * 2.0f) * 0.5f;
            if (v != last || a != lastAct) { last = v; lastAct = a; repaint (meterArea (meter)); repaint (meterArea (activity)); }
        }
    private:
        DeEsser& p;
        std::vector<Slider*> rows;
        ComboBox *modeBox = nullptr, *detectBox = nullptr;
        ToggleButton* listenBtn = nullptr;
        Rectangle<int> modeLabel, detectLabel, meter, activity;
        float last = std::numeric_limits<float>::quiet_NaN(), lastAct = std::numeric_limits<float>::quiet_NaN();
    };

    //==============================================================================
    class NoiseReductionEditor : public PanelEditor
    {
    public:
        explicit NoiseReductionEditor (NoiseReduction& n) : PanelEditor (n, 1004, 405), p (n)
        {
            modeBox = &combo (*n.mode);
            levelBox = &combo (*n.intensity);
            chBox = &combo (*n.channels);
            chBox->setTooltip (juce::String (u8"Mono: un solo calcolo per entrambi i lati (met\u00e0 CPU), adatto a un microfono"));
            mix = &knob (*n.outGain, "Uscita");
            mix->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            gateKnob = &knob (*n.gate, "Silenzio pause");
            gateKnob->setTooltip ("Abbassa ancora il fondo che resta quando non parli (fino a -30 dB).\nPer la voce parlata: con canto o strumenti lascialo a 0.");
            makeBig (*mix); makeBig (*gateKnob);
            postBtn = &toggle (*n.postFilter, "Pulizia extra (solo DeepFilterNet)");
            postBtn->setTooltip ("Toglie un altro po' del rumore rimasto. Spegnila se la voce suona meno naturale.");
            modeBox->setTooltip (juce::String (u8"Voce rapida: la nostra rete, solo 10 ms di ritardo; va bene anche dal vivo e con buffer piccoli.\n"
                                 u8"DeepFilterNet: molto accurata sulla voce, 40 ms di ritardo.\n"
                                 u8"RNNoise: leggerissimo, per rumori costanti.\n"
                                 u8"Spettrale: non \u00e8 una rete neurale, non altera musica, canto e strumenti;\n"
                                 u8"ideale per fruscio e ventole (impara il rumore da solo in 1-2 secondi)."));
            levelBox->setTooltip (juce::String (u8"Quanto pu\u00f2 abbassare il rumore: pi\u00f9 forte = pi\u00f9 silenzio tra le parole,\nma la voce pu\u00f2 suonare meno naturale."));
            postBtn->getProperties().set ("bq.left", true);
            resized();
        }
        void resized() override
        {
            beginPanels();
            auto r = content();
            showGraph (r.removeFromLeft (440));
            r.removeFromLeft (gap);
            auto a = panel (r.removeFromTop (166), {}, Weight::bare);
            modeLabel = a.removeFromTop (20); a.removeFromTop (2);
            modeBox->setBounds (a.removeFromTop (32));
            a.removeFromTop (8);
            auto two = a.removeFromTop (54);
            auto lv = two.removeFromLeft ((two.getWidth() - pad) / 2);
            two.removeFromLeft (pad);
            levelLabel = lv.removeFromTop (20); levelBox->setBounds (lv.removeFromBottom (32));
            chLabel = two.removeFromTop (20); chBox->setBounds (two.removeFromBottom (32));
            postBtn->setBounds (a.removeFromBottom (32).withWidth (420).translated (-3, 0));
            r.removeFromTop (gap);
            // comandi a sinistra, quello che stanno facendo a destra
            auto k = panel (r, {}, Weight::primary);
            fillRow ({ gateKnob, mix }, k.removeFromLeft (284));
            k.removeFromLeft (20);
            k = k.withTrimmedTop (10);
            meter = k.removeFromTop (meterH);
            k.removeFromTop (12);
            info = k;
        }
        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            caption (g, modeLabel, "Algoritmo");
            caption (g, levelLabel, juce::String (u8"Intensit\u00e0"));
            caption (g, chLabel, "Canali");
            const float gr = p.meterA.load(), fr = glide (barOf (meter), jlimit (0.0f, 1.0f, -gr / 40.0f));
            paintMeter (g, meter, "Riduzione", dbText (gr), 1.0f - fr, 1.0f);
            if (g.clipRegionIntersects (info)) note (g, info, withoutLatency (p.statusText()), 6);
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 10.0f);
            const auto s = p.statusText();
            if (v != last) { last = v; repaint (meterArea (meter)); }
            if (s != lastStatus) { lastStatus = s; repaint (info); }
        }
    private:
        NoiseReduction& p;
        ComboBox *modeBox = nullptr, *levelBox = nullptr, *chBox = nullptr;
        Slider *mix = nullptr, *gateKnob = nullptr;
        ToggleButton* postBtn = nullptr;
        Rectangle<int> modeLabel, levelLabel, chLabel, info, meter;
        float last = std::numeric_limits<float>::quiet_NaN();
        String lastStatus;
    };

    //==============================================================================
    class VoiceDeepenerEditor : public PanelEditor
    {
    public:
        explicit VoiceDeepenerEditor (VoiceDeepener& v) : PanelEditor (v, 834, 384), p (v)
        {
            amt = &knob (*v.amount, juce::String (u8"Intensit\u00e0"));
            amt->setTooltip (juce::String (u8"0% = invariato. 50% = mezzo semitono sotto, bassi pi\u00f9 pieni, voce pi\u00f9 costante; 100% = un semitono sotto."));
            modeBox = &combo (*v.mode);
            modeBox->setTooltip ("Normale: naturale. Incisiva: circa il doppio dei bassi e del livellamento.");
            gain = &knob (*v.outGain, "Uscita");
            gain->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            makeBig (*amt); makeBig (*gain);
            resized();
        }
        void resized() override
        {
            beginPanels();
            auto r = content();
            showDisplay (r.removeFromLeft (r.getHeight()), DisplayKind::orb);
            r.removeFromLeft (gap);
            auto x = panel (r.removeFromTop (40), {}, Weight::bare);
            modeLabel = x.removeFromLeft (84); modeBox->setBounds (x);
            r.removeFromTop (gap);
            // sotto a ogni manopola quello che produce: l'intonazione e il livello della voce
            auto k = panel (r, {}, Weight::primary);
            info = k.removeFromBottom (46);
            k.removeFromBottom (10);
            seat (*amt, k.removeFromLeft (k.getWidth() / 2), 156);
            seat (*gain, k, 116);
        }
        void paintExtra (Graphics& g) override
        {
            caption (g, modeLabel, "Modo");
            if (! g.clipRegionIntersects (info)) return;
            const float st = -p.amount->get() * 0.01f;
            const String vals[] { String (st == 0.0f ? 0.0f : st, 2) + " semitoni", dbText (p.meterA.load(), true) };
            const char* names[] { "Intonazione", "Livello della voce" };
            for (int i = 0; i < 2; ++i)
            {
                auto c = info.withX (info.getX() + info.getWidth() * i / 2).withWidth (info.getWidth() / 2);
                g.setColour (Palette::textDim); g.setFont (uiFont (12.5f));
                g.drawText (names[i], c.removeFromTop (19), Justification::centred);
                g.setColour (i == 1 ? EditorArt::measureLight() : Palette::text); g.setFont (numberFont (18.0f, true));   // viola: il livello misurato
                g.drawText (vals[i], c, Justification::centred);
            }
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 10.0f), a = p.amount->get();
            if (v != last || a != lastAmt) { last = v; lastAmt = a; repaint (info); }
        }
    private:
        VoiceDeepener& p;
        Slider *amt = nullptr, *gain = nullptr;
        ComboBox* modeBox = nullptr;
        Rectangle<int> modeLabel, info;
        float last = std::numeric_limits<float>::quiet_NaN(), lastAmt = std::numeric_limits<float>::quiet_NaN();
    };

    class DynamicBandEditor : public PanelEditor
    {
    public:
        explicit DynamicBandEditor (DynamicBand& d) : PanelEditor (d, 1084, 484), p (d)
        {
            rows = { &knob (*d.lowF, "Inizio banda"), &knob (*d.highF, "Fine banda"),
                     &knob (*d.threshold, "Soglia"), &knob (*d.range, "Riduzione massima"),
                     &knob (*d.ratio, "Rapporto"), &knob (*d.knee, "Ginocchio (knee)"),
                     &knob (*d.attack, "Attacco"), &knob (*d.release, "Rilascio"),
                     &knob (*d.lookahead, "Look-ahead"), &knob (*d.outGain, "Uscita") };
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                paintBand (g, r, xOf (p.lowF->get()), xOf (jmax (p.lowF->get() * 1.01f, p.highF->get())), "Banda");
            };
            rows[0]->setTooltip ("Da dove parte la zona controllata: sotto questa frequenza il suono non viene toccato.");
            rows[1]->setTooltip ("Dove finisce la zona controllata: sopra questa frequenza il suono non viene toccato.");
            rows[2]->setTooltip (juce::String (u8"Livello da cui la banda inizia ad abbassarsi. Abbassala per intervenire pi\u00f9 spesso."));
            rows[4]->setTooltip (juce::String (u8"Quanto stringe sopra la soglia: con 4:1, 4 dB in pi\u00f9 all'ingresso diventano 1 dB in uscita."));
            rows[5]->setTooltip (juce::String (u8"0 = interviene di colpo alla soglia; valori alti = entra gradualmente gi\u00e0 prima, pi\u00f9 naturale."));
            rows[6]->setTooltip ("Quanto in fretta abbassa: 0% = quasi all'istante, 100% = circa un quarto di secondo.");
            rows[7]->setTooltip ("Quanto in fretta torna su: 0% = circa un decimo di secondo, 100% = circa due secondi.");
            rows[9]->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            rows[3]->setTooltip (juce::String (u8"Di quanto pu\u00f2 abbassare la banda al massimo. Tienila bassa per un intervento discreto."));
            rows[8]->setTooltip (juce::String (u8"Il compressore vede i picchi in anticipo. La latenza dell'effetto \u00e8 il look-ahead + 1 ms (con 1 ms: 2 ms = 96 campioni a 48 kHz; con 0 nessuna latenza)."));
            resized();
        }
        void resized() override
        {
            beginPanels();
            auto r = content();
            showGraph (r.removeFromLeft (400));
            r.removeFromLeft (gap);
            // cinque colonne uguali: Compressione (4) e Uscita (1), poi Banda (2) e Tempi (3)
            const int cw = (r.getWidth() - gap - 4 * pad) / 5, rowH = titleH + cellH (104) + 12;
            auto row = r.removeFromTop (rowH);
            fillRow ({ rows[2], rows[4], rows[3], rows[5] }, panel (row.removeFromLeft (4 * cw + 2 * pad), "Compressione", Weight::primary));
            row.removeFromLeft (gap);
            fillRow ({ rows[9] }, panel (row, "Livello"));
            r.removeFromTop (gap);
            row = r.removeFromTop (rowH);
            fillRow ({ rows[0], rows[1] }, panel (row.removeFromLeft (2 * cw + 2 * pad), "Banda"));
            row.removeFromLeft (gap);
            fillRow ({ rows[6], rows[7], rows[8] }, panel (row, "Tempi"));
            r.removeFromTop (gap);
            auto m = panel (r, {}, Weight::bare);
            meter = m.removeFromTop (meterH);
            info = m.removeFromBottom (18);
        }
        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            const float gr = -std::abs (p.meterA.load()), full = jmax (1.0f, p.range->get());
            const float fr = glide (barOf (meter), jlimit (0.0f, 1.0f, -gr / full));
            paintMeter (g, meter, "Riduzione (fondo scala = riduzione massima)", dbText (gr), 1.0f - fr, 1.0f);
            note (g, info, "A riposo il segnale passa intatto: la fase cambia solo mentre comprime.", 1, Justification::centredLeft);
        }
        void repaintChanged() override
        {
            // la barra dipende anche dal range
            const float v = std::round (p.meterA.load() * 10.0f), rg = p.range->get();
            if (v != last || rg != lastRange) { last = v; lastRange = rg; repaint (meterArea (meter)); }
        }
    private:
        DynamicBand& p;
        std::vector<Slider*> rows;
        Rectangle<int> info, meter;
        float last = std::numeric_limits<float>::quiet_NaN();
        float lastRange = -1.0f;
    };

//==============================================================================
    class PitchCorrectorEditor : public EditorBase, public TooltipClient
    {
    public:
        explicit PitchCorrectorEditor (PitchCorrector& a) : EditorBase (a, 944, 628), p (a)
        {
            keyBox = &combo (*a.key);
            scaleBox = &combo (*a.scale);
            rangeBox = &combo (*a.range);
            keyBox->setTooltip (juce::String (u8"Tonalit\u00e0: C# e Db sono la stessa nota (es. Bb minor = A# / Bb + Minore)."));
            rangeBox->setTooltip (juce::String (u8"Nota pi\u00f9 grave della voce. Pi\u00f9 \u00e8 alta, pi\u00f9 bassa \u00e8 la latenza (Grave ~11 ms, Media ~9 ms, Acuta ~6 ms a 48 kHz)."));
            stabBox = &combo (*a.stabilizer);
            stabBox->setTooltip ("Una nota nuova viene presa solo se la voce ci resta per un po': niente salti quando la voce oscilla tra due note.");
            rows = { &knob (*a.speed, "Retune"), &knob (*a.sustain, "Note tenute"), &knob (*a.amount, juce::String (u8"Intensit\u00e0")),
                     &knob (*a.tolerance, "Tolleranza"), &knob (*a.refA, "Riferimento La"),
                     &knob (*a.dblMix, "Doubler mix"), &knob (*a.dblWidth, "Doubler larghezza"),
                     &knob (*a.outGain, "Uscita") };
            rows[5]->setTooltip ("Aggiunge due copie della voce corretta, leggermente sfasate e stonate come due riprese cantate (0% = spento).");
            rows[6]->setTooltip ("Quanto le due copie del doubler sono aperte a sinistra e a destra (solo tracce stereo).");
            rows[0]->setTooltip ("Quanto in fretta la voce va sulla nota (costante di tempo). 0 = istantaneo (effetto robotico), 10-50 ms = naturale ma intonato, oltre = leggero.\n"
                                 "Valori negativi (fino a -3 ms): istantaneo con un piccolo scatto oltre la nota a ogni cambio.");
            rows[1]->setTooltip (juce::String (u8"Sulle note tenute: negativo = correzione pi\u00f9 lenta, passa il vibrato naturale (-100 = quasi tutto); positivo = ancora pi\u00f9 rapida e piatta."));
            rows[2]->setTooltip (juce::String (u8"Quanta correzione: 100% = fino alla nota, 50% = a met\u00e0 strada."));
            rows[3]->setTooltip ("Entro questi cent dalla nota la voce non viene toccata (come Flex-Tune): 0 = corregge sempre, 20-50 = lascia le piccole sfumature naturali.");
            rows[4]->setTooltip (juce::String (u8"Frequenza del La di riferimento (440 Hz standard). Cambiala solo se la base \u00e8 accordata diversamente (es. 432 o 442 Hz)."));
            rows[7]->setTooltip ("Volume in uscita dall'autotune (0 dB = invariato).");
            scaleBox->setTooltip (tipScale);
            rows[0]->getProperties().set ("bq.big", true);
            rows[2]->getProperties().set ("bq.big", true);
            resized();
        }
        void resized() override
        {
            auto all = content();
            auto top = all.removeFromTop (322);
            auto r = splitOrb (top, 322);
            // come metaTune: Speed e Amount grandi, Sustain piu' piccola in mezzo; i nomi sulla stessa riga
            auto big = r.removeFromTop (174);
            const int bw = big.getWidth();
            auto put = [&] (int i, int cx, int d, int w) { placeKnob (*rows[(size_t) i], EditorArt::knobCell (*rows[(size_t) i], cx, big.getBottom(), d, w)); };
            put (0, big.getX() + bw * 18 / 100, 146, bw * 36 / 100);
            put (2, big.getRight() - bw * 18 / 100, 146, bw * 36 / 100);
            put (1, big.getCentreX(), 104, bw * 28 / 100);
            r.removeFromTop (6);
            placeKnobs ({ rows[3], rows[4], rows[5], rows[6], rows[7] }, r, 108);
            sections.clearQuick();
            all.removeFromTop (10);
            auto strip = all.removeFromTop (76);
            strip = strip.reduced (0, 10);
            const int cw = (strip.getWidth() - 3 * 12) / 4;
            auto cell = [&] (ComboBox* c, Rectangle<int>& lab)
            {
                auto x = strip.removeFromLeft (cw);
                strip.removeFromLeft (12);
                lab = x.removeFromTop (20).withLeft (x.getX() - 8);   // il nome si disegna 10 px piu' a destra
                c->setBounds (x.withHeight (34));
            };
            cell (keyBox, keyLab); cell (scaleBox, scaleLab); cell (stabBox, stabLab); cell (rangeBox, rangeLab);
            all.removeFromTop (10);
            // in basso: tastiera di un'ottava e, accanto, nota sentita e correzione
            auto bot = all.removeFromTop (158);
            notesArea = bot.removeFromLeft (560).reduced (0, 2);
            notesPanel = notesArea.expanded (8, 2);   // con l'alone del tasto acceso
            bot.removeFromLeft (10);
            readPanel = bot;
            auto q = readPanel.withTrimmedLeft (22).reduced (0, 12);
            noteArea = q.removeFromTop (70);
            q.removeFromTop (6);
            info = q.removeFromTop (18);
            q.removeFromTop (9);
            meter = q.removeFromTop (10).toFloat();
            scaleArea = q.withTrimmedTop (6).withHeight (14);
        }
        void paintExtra (Graphics& g) override
        {
            using namespace Palette;
            g.setColour (text.withAlpha (0.85f));
            g.setFont (uiFont (13.0f));
            g.drawText (juce::String (u8"Tonalit\u00e0"), keyLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("Scala", scaleLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("Stabilizzatore nota", stabLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("Voce", rangeLab.withTrimmedLeft (10), Justification::centredLeft);
            if (g.clipRegionIntersects (notesPanel)) paintKeyboard (g);
            if (g.clipRegionIntersects (readPanel))  paintReadout (g);
        }
        /** Tastiera di vetro scuro: le note permesse hanno la barra arancio alla base, quella cantata si accende di viola. */
        void paintKeyboard (Graphics& g)
        {
            const int act = p.activeNotes();
            const int heard = p.meterA.load() >= 0.0f ? ((int) std::round (p.meterA.load()) % 12 + 12) % 12 : -1;
            for (int pass = 0; pass < 2; ++pass)
                for (int k = 0; k < 12; ++k)
                {
                    const bool black = isBlack (k);
                    if (black != (pass == 1)) continue;
                    const bool on = ((act >> k) & 1) != 0;
                    const auto r = noteCell (k).toFloat();
                    glassKey (g, r, black, on, on ? 1.0f : 0.0f, k == heard, false, k == hoverKey, glow(), 6.0f);
                    g.setColour (k == heard ? (on ? Colour (0xff221b1c) : Palette::text) : on ? Palette::text : Palette::textDim.withAlpha (0.6f));
                    g.setFont (numberFont (black ? 13.0f : 15.5f, true));
                    g.drawText (PitchCorrector::noteClass (k), r.withTrimmedBottom (11.0f).toNearestInt(), Justification::centredBottom);
                }
        }
        /** Un tasto (usato anche dal vocoder). ember = luce arancio alla base, lit = tasto acceso, white = nota cantata (quasi bianca). */
        static void glassKey (Graphics& g, Rectangle<float> r, bool black, bool on, float ember, bool lit, bool white, bool hot, float gl, float rad)
        {
            using namespace Palette;
            Path key; key.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), rad, rad, false, false, true, true);
            if (lit)
            {
                // nota misurata: viola pieno se e' permessa, viola spento se la voce passa su una nota esclusa
                const float e = jmin (6.0f, rad);
                const auto tint = EditorArt::measure();
                const auto c0 = white ? Colour (0xffffffff) : on ? Colour (0xfff5e3e6) : Colour (0xff88646a);
                const auto c1 = white ? EditorArt::measureLight() : on ? tint.darker (black ? 0.25f : 0.05f) : Colour (0xff43393a);
                g.setColour (tint.withAlpha (0.05f + 0.27f * gl)); g.fillRoundedRectangle (r.expanded (e), rad + e);
                g.setColour (tint.withAlpha (0.12f + 0.43f * gl)); g.fillRoundedRectangle (r.expanded (e * 0.45f), rad + e * 0.45f);
                g.setGradientFill (ColourGradient (c0, 0, r.getY(), c1, 0, r.getBottom(), false));
                g.fillPath (key);
                if (! white && r.getWidth() > 30.0f)
                {
                    const auto bar = Rectangle<float> (r.getWidth() * 0.62f, 3.0f).withCentre ({ r.getCentreX(), r.getBottom() - 6.0f });
                    if (on) { g.setColour (Colour (0xffb60e2a)); g.fillRoundedRectangle (bar, 1.5f); }   // arancio scuro: il rosso e' solo per i pericoli
                }
            }
            else
            {
                if (black) { g.setColour (Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (r.expanded (1.6f, 0.0f).withTrimmedTop (2.0f).translated (0.0f, 2.0f), rad); }
                const auto c0 = black ? (on ? Colour (0xff2d2929) : Colour (0xff0f0d0d)) : (on ? Colour (0xff67595b) : Colour (0xff231f20));
                const auto c1 = black ? (on ? Colour (0xff141112) : Colour (0xff080707)) : (on ? Colour (0xff373233) : Colour (0xff181616));
                g.setGradientFill (ColourGradient (c0, 0, r.getY(), c1, 0, r.getBottom(), false));
                g.fillPath (key);
                if (ember > 0.0f)
                {
                    // luce che sale dalla base e sfuma presto: il tasto resta di vetro scuro
                    ColourGradient e (accent.withAlpha (0.0f), 0, r.getY() + r.getHeight() * 0.48f, accent.withAlpha (jmin (1.0f, (0.10f + 0.40f * gl) * ember)), 0, r.getBottom(), false);
                    e.addColour (0.55, accent.withAlpha (jmin (1.0f, (0.02f + 0.09f * gl) * ember)));
                    g.setGradientFill (e);
                    g.fillPath (key);
                    const auto bar = Rectangle<float> (r.getWidth() * 0.62f, 3.0f).withCentre ({ r.getCentreX(), r.getBottom() - 6.0f });
                    g.setColour (accentLight.withAlpha (0.95f * ember)); g.fillRoundedRectangle (bar, 1.5f);
                }
            }
            if (hot) { g.setColour (Colours::white.withAlpha (0.10f)); g.fillPath (key); }
            g.setColour (Colour (0xff070607));
            g.strokePath (key, PathStrokeType (1.0f));
            g.setColour (Colours::white.withAlpha (on || lit ? 0.16f : 0.06f));
            g.fillRect (Rectangle<float> (r.getX() + 1.0f, r.getY() + 1.0f, r.getWidth() - 2.0f, 1.0f));
        }
        /** Nota sentita, nota d'arrivo e correzione applicata. */
        void paintReadout (Graphics& g)
        {
            using namespace Palette;
            const float note = p.meterA.load(), target = p.meterC.load(), cents = p.meterB.load();
            auto a = noteArea;
            const auto head = a.removeFromTop (18);
            g.setColour (text.withAlpha (0.85f));
            g.setFont (uiFont (13.0f));
            g.drawText ("Nota", head, Justification::centredLeft);
            const Font bigF (numberFont (48.0f, true));
            const auto name = note >= 0.0f ? PitchCorrector::noteName (note) : String();
            g.setFont (bigF);
            g.setColour (EditorArt::measureLight());
            g.drawText (name, a, Justification::centredLeft);
            if (note < 0.0f)
            {
                g.setColour (textDim); g.setFont (uiFont (15.0f));
                g.drawText ("Canta per vedere la nota", a, Justification::centredLeft);
            }
            if (note >= 0.0f)
            {
                const float dev = (note - std::round (note)) * 100.0f;
                auto x = a.withTrimmedLeft ((int) GlyphArrangement::getStringWidth (bigF, name) + 12);
                g.setColour (textDim);
                g.setFont (numberFont (13.5f));
                g.drawText (String (dev >= 0 ? "+" : "") + String (roundToInt (dev)) + " cent", x.withTrimmedTop (12), Justification::centredLeft);
                if (target >= 0.0f)
                {
                    // freccia e nota d'arrivo
                    const auto tn = PitchCorrector::noteName (target);
                    const Font tf (numberFont (36.0f, true));
                    g.setFont (tf);
                    g.setColour (accentLight);
                    g.drawText (tn, a, Justification::centredRight);
                    const float ax = (float) a.getRight() - GlyphArrangement::getStringWidth (tf, tn) - 16.0f, ay = (float) a.getCentreY() + 2.0f;
                    Path ar; ar.startNewSubPath (ax - 22.0f, ay); ar.lineTo (ax, ay);
                    ar.startNewSubPath (ax - 6.0f, ay - 5.0f); ar.lineTo (ax, ay); ar.lineTo (ax - 6.0f, ay + 5.0f);
                    g.setColour (accent);
                    g.strokePath (ar, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
                }
                else
                {
                    g.setFont (uiFont (13.0f));
                    g.drawText ("Accendi una nota", a.withTrimmedTop (12), Justification::centredRight);
                }
            }
            // correzione applicata: -100 ... +100 cent, dal centro verso il lato della correzione
            g.setColour (text.withAlpha (0.85f));
            g.setFont (uiFont (13.0f));
            g.drawText ("Correzione", info, Justification::centredLeft);
            g.setColour (EditorArt::measureLight());
            g.setFont (numberFont (14.0f, true));
            g.drawText (String (roundToInt (cents) > 0 ? "+" : "") + String (roundToInt (cents)) + " cent", info, Justification::centredRight);
            const float c = jlimit (-100.0f, 100.0f, cents);
            const float p1 = glide (meter, 0.5f + c / 200.0f), k = jmin (1.0f, std::abs (p1 - 0.5f) * 2.0f);
            PluginLook::solidBar (g, meter, 0.0f, 0.0f, 0.0f, true, false);
            const float cx = meter.getCentreX(), hx = jlimit (meter.getX() + 5.0f, meter.getRight() - 5.0f, meter.getX() + p1 * meter.getWidth()), cy = meter.getCentreY();
            if (std::abs (hx - cx) > 0.5f)
            {
                const auto fill = Rectangle<float>::leftTopRightBottom (jmin (cx, hx), meter.getY(), jmax (cx, hx), meter.getBottom());
                g.setColour (EditorArt::measure().withAlpha (0.24f * k)); g.fillRoundedRectangle (fill.expanded (3.0f), 7.0f);
                g.setGradientFill (ColourGradient (Colour (0xff915861), cx, 0.0f, EditorArt::measureLight(), hx < cx ? meter.getX() : meter.getRight(), 0.0f, false));
                g.fillRoundedRectangle (fill, jmin (5.0f, fill.getWidth() * 0.5f));
            }
            g.setColour (Colours::white.withAlpha (0.35f)); g.fillRect (Rectangle<float> (1.0f, meter.getHeight()).withCentre ({ cx, cy }));
            g.setGradientFill (ColourGradient (EditorArt::measure().withAlpha (0.9f * k), hx, cy, EditorArt::measure().withAlpha (0.0f), hx + 10.0f, cy, true));
            g.fillEllipse (Rectangle<float> (20.0f, 20.0f).withCentre ({ hx, cy }));
            g.setColour (EditorArt::measureLight()); g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre ({ hx, cy }));
            g.setColour (textDim);
            g.setFont (numberFont (11.8f));
            g.drawText ("-100", scaleArea, Justification::centredLeft);
            g.drawText ("0", scaleArea, Justification::centred);
            g.drawText ("+100", scaleArea, Justification::centredRight);
        }
        void repaintChanged() override
        {
            const float a = std::round (p.meterA.load() * 100.0f), c = std::round (p.meterB.load()), t = p.meterC.load();
            if (a != lastA || c != lastC || t != lastT)
            {
                lastA = a; lastC = c; lastT = t;
                repaint (readPanel);
            }
            const int act = p.activeNotes();
            const int heard = p.meterA.load() >= 0.0f ? ((int) std::round (p.meterA.load()) % 12 + 12) % 12 : -1;
            if (act != lastAct || heard != lastHeard) { lastAct = act; lastHeard = heard; repaint (notesPanel); }
        }
        void mouseDown (const MouseEvent& e) override
        {
            const int k = keyAt (e.getPosition());
            if (k >= 0) toggleNote (k);
        }
        void mouseMove (const MouseEvent& e) override
        {
            const int k = keyAt (e.getPosition());
            if (k != hoverKey) { hoverKey = k; repaint (notesPanel); }
        }
        void mouseExit (const MouseEvent&) override { if (hoverKey >= 0) { hoverKey = -1; repaint (notesPanel); } }
        static bool isBlack (int k) { return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
        int keyAt (Point<int> pos) const
        {
            for (int k = 0; k < 12; ++k) if (isBlack (k) && noteCell (k).contains (pos)) return k;
            for (int k = 0; k < 12; ++k) if (! isBlack (k) && noteCell (k).contains (pos)) return k;
            return -1;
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
            repaint (notesPanel);
        }
        Rectangle<int> noteCell (int k) const
        {
            static const int whiteIdx[12] = { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6 };
            static const int blackAfter[12] = { -1, 0, -1, 1, -1, -1, 3, -1, 4, -1, 5, -1 };
            const float ww = (float) notesArea.getWidth() / 7.0f, x0 = (float) notesArea.getX();
            if (whiteIdx[k] >= 0)
                return Rectangle<float> (x0 + (float) whiteIdx[k] * ww, (float) notesArea.getY(), ww, (float) notesArea.getHeight()).reduced (1.0f, 0.0f).toNearestInt();
            const float bw = ww * 0.58f;
            return Rectangle<float> (x0 + (float) (blackAfter[k] + 1) * ww - bw * 0.5f, (float) notesArea.getY(), bw, (float) notesArea.getHeight() * 0.6f).toNearestInt();
        }

        /** Nuvolette delle parti disegnate (etichette dei menu, tasti delle note, indicatori). */
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            if (keyLab.contains (m))   return keyBox->getTooltip();
            if (scaleLab.contains (m)) return tipScale;
            if (stabLab.contains (m))  return stabBox->getTooltip();
            if (rangeLab.contains (m)) return rangeBox->getTooltip();
            if (notesPanel.contains (m))
                return juce::String (u8"Note su cui la voce pu\u00f2 andare (piene = attive). Clic su un tasto per accenderlo o spegnerlo: si passa alla scala "
                       u8"Personalizzata partendo dalle note attuali. Il trattino indica la nota che stai cantando.");
            if (readPanel.withBottom (info.getY()).contains (m))
                return juce::String (u8"Nota che stai cantando, quanti cent \u00e8 lontana dal centro e la nota su cui viene portata.");
            if (readPanel.contains (m))
                return "Correzione applicata in questo momento, in cent (barra a destra = verso l'alto).";
            return {};
        }
        static constexpr const char8_t* tipScale = u8"Note permesse: la voce va sempre su quella pi\u00f9 vicina. Cromatica = tutte e 12. "
                                                u8"Maggiore/minore e le altre usano la tonalit\u00e0 scelta sopra. Personalizzata = solo le note accese nei tasti.";
    private:
        PitchCorrector& p;
        ComboBox *keyBox = nullptr, *scaleBox = nullptr, *rangeBox = nullptr, *stabBox = nullptr;
        std::vector<Slider*> rows;
        Rectangle<int> keyLab, scaleLab, rangeLab, stabLab, noteArea, info, notesArea, notesPanel, readPanel, scaleArea;
        int lastAct = -1, lastHeard = -2, hoverKey = -1;
        Rectangle<float> meter;
        float lastA = std::numeric_limits<float>::quiet_NaN(), lastC = lastA, lastT = lastA;
    };

    class VoiceRestoreEditor : public PanelEditor, public TooltipClient
    {
    public:
        explicit VoiceRestoreEditor (VoiceRestore& v) : PanelEditor (v, 1044, 620), p (v)
        {
            algoBox = &combo (*v.algo);
            algoBox->setTooltip (tipAlgo);
            rows = { &knob (*v.mix, "Mix"), &knob (*v.mixLow, "Mix bassi"), &knob (*v.mixMid, "Mix medi"),
                     &knob (*v.mixHigh, "Mix alti"), &knob (*v.xLow, "Incrocio bassi/medi"), &knob (*v.xHigh, "Incrocio medi/alti"),
                     &knob (*v.inGain, "Ingresso"), &knob (*v.outGain, "Uscita") };
            enableSpectrum();
            graphKeys = { { EditorArt::inputKey(), "Originale" }, { Palette::measure, "Restaurata" } };
            rows[0]->getProperties().set ("bq.big", true);
            rows[0]->setTooltip ("Quanto restauro: 0% = voce originale, 100% = tutta restaurata. Se senti artefatti, abbassalo un po'.");
            rows[1]->setTooltip ("Quanto restauro nei bassi (sotto l'incrocio bassi/medi), in proporzione al Mix: qui finiscono i bassi ricostruiti.");
            rows[2]->setTooltip ("Quanto restauro nei medi (tra i due incroci), in proporzione al Mix.");
            rows[3]->setTooltip ("Quanto restauro negli alti (sopra l'incrocio medi/alti), in proporzione al Mix: qui finiscono gli alti ricostruiti.");
            rows[4]->setTooltip ("Dove finiscono i bassi e iniziano i medi, per i Mix per banda.");
            rows[5]->setTooltip ("Dove finiscono i medi e iniziano gli alti, per i Mix per banda.");
            rows[6]->setTooltip (juce::String (u8"Volume prima del restauro: alzalo solo se la voce \u00e8 molto bassa."));
            rows[7]->setTooltip ("Volume dopo il restauro.");
            resized();
        }
        void resized() override
        {
            beginPanels();
            auto all = content();
            const int row1 = cellH (138) + 24, row2 = titleH + cellH (100) + 12;
            auto r = all.removeFromTop (row1 + gap + row2);
            showDisplay (r.removeFromLeft (r.getHeight() - 14), DisplayKind::orb);
            r.removeFromLeft (gap);
            auto top = r.removeFromTop (row1);
            auto a = panel (top.removeFromLeft (270), {}, Weight::bare);
            algoLab = a.removeFromTop (20); a.removeFromTop (4);
            algoBox->setBounds (a.removeFromTop (32));
            a.removeFromTop (14);
            info = a;
            top.removeFromLeft (gap);
            // il segnale va da sinistra a destra: ingresso, quanto restauro, uscita
            auto k = panel (top, {}, Weight::primary);
            seat (*rows[6], k.removeFromLeft (100), 90);
            seat (*rows[7], k.removeFromRight (100), 90);
            seat (*rows[0], k, 138);
            r.removeFromTop (gap);
            // in ordine di frequenza: bassi, incrocio, medi, incrocio, alti
            fillRow ({ rows[1], rows[4], rows[2], rows[5], rows[3] }, panel (r, "Restauro per banda"));
            all.removeFromTop (gap);
            graph = all;
        }
        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            caption (g, algoLab, "Algoritmo");
            if (g.clipRegionIntersects (info)) paintStatus (g);
            if (! g.clipRegionIntersects (graph)) return;
            // spettro: originale pieno, restaurato come linea
            const auto plot = GraphFace::plotOf (graph).toFloat();
            auto xOf = [plot] (float hz) { return plot.getX() + plot.getWidth() * (float) (std::log2 (hz / 40.0f) / std::log2 (22000.0f / 40.0f)); };
            face.draw (g, graph, backdrop, backdropScale, graphKeys, graphTicks, xOf);
            drawSpectrum (g, plot, xOf, specTop, specBottom);
        }
        /** Cosa sta facendo il restauro: una riga per zona della voce, nome a sinistra e stato a destra. */
        void paintStatus (Graphics& g)
        {
            if (! p.ready.load()) { note (g, info, "Sto ascoltando la voce: serve circa un secondo di parlato.", 3); return; }
            auto hz = [] (float f) { return f >= 1000.0f ? String (f / 1000.0f, 1) + " kHz" : String (roundToInt (f)) + " Hz"; };
            const float lo = p.lowCut.load(), hi = p.gapStart.load();
            const int gaps = p.midGaps.load(), clips = p.clipsFixed.load();
            const String rows4[][2] { { "Bassi", lo > 0.0f ? "ricostruiti sotto " + hz (lo) : String ("completi") },
                                      { "Medi", gaps > 0 ? String (gaps) + (gaps == 1 ? " buco riempito" : " buchi riempiti") : String ("completi") },
                                      { "Alti", hi > 0.0f ? "ricostruiti sopra " + hz (hi) : String ("completi") },
                                      { "Eco e rumore", p.removed.load() < -0.5f ? String (p.removed.load(), 1) + " dB" : String ("niente da togliere") },
                                      { "Picchi tagliati", clips > 0 ? String (clips) + (clips == 1 ? " riparato" : " riparati") : String ("nessuno") } };
            auto r = info;
            const int h = info.getHeight() / 5;
            for (auto& q : rows4)
            {
                const auto line = r.removeFromTop (h);
                g.setFont (uiFont (13.0f));
                g.setColour (Palette::textDim); g.drawText (q[0], line, Justification::centredLeft);
                g.setColour (EditorArt::measureLight()); g.drawText (q[1], line, Justification::centredRight);
            }
        }
        void repaintChanged() override
        {
            const auto s = p.statusText();   // il grafico si ridisegna solo quando passa l'audio (audioChanged)
            if (s != lastStatus) { lastStatus = s; repaint (info); }
        }
        void audioChanged() override { repaint (graph); }
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            if (algoLab.contains (m)) return tipAlgo;
            if (graph.contains (m)) return "Spettro della voce: area piena = originale, linea = restaurata. Dove l'area manca (bassi o alti tagliati) la linea mostra le frequenze ricostruite.";
            if (info.contains (m)) return "Cosa sta ricostruendo il restauro in questo momento: bande ricostruite, quanto eco e rumore toglie, picchi riparati.";
            return {};
        }
        static constexpr const char8_t* tipAlgo = u8"Studio: toglie rumore ed eco, ricostruisce le frequenze mancanti e d\u00e0 il timbro di una voce registrata in studio. "
                                               u8"Naturale: come Studio ma lascia il timbro originale. Delicata: pulizia leggera, resta un po' di ambiente. "
                                               u8"Solo ricostruzione: non toglie rumore n\u00e9 eco, ricostruisce solo le frequenze e il timbro.";
    private:
        VoiceRestore& p;
        ComboBox* algoBox = nullptr;
        std::vector<Slider*> rows;
        Rectangle<int> algoLab, info, graph;
        GraphFace face;
        String lastStatus;
    };

    inline AudioProcessorEditor* VoiceRestore::createEditor()        { return new VoiceRestoreEditor (*this); }

    inline AudioProcessorEditor* PitchCorrector::createEditor()      { return new PitchCorrectorEditor (*this); }

    class AutoVocoderEditor : public EditorBase, public TooltipClient
    {
    public:
        explicit AutoVocoderEditor (AutoVocoder& a) : EditorBase (a, 964, 740), p (a)
        {
            // un solo menu, senza teoria: la tonalita' della canzone (maggiore e relativa minore hanno le stesse note)
            keyBox = &songKey;
            addAndMakeVisible (songKey);
            for (int k = 0; k < 12; ++k) songKey.addItem (songKeyName (k), k + 1);
            songKey.setTooltip (juce::String (u8"Scegli la tonalit\u00e0 della canzone (la trovi su internet cercando titolo + key). "
                                u8"Maggiore e relativa minore hanno le stesse note, quindi vanno bene tutte e due: l'effetto si adatta da solo alla scala."));
            songKey.onChange = [this]
            {
                const int id = songKey.getSelectedId();
                if (id <= 0) return;
                setChoice (*p.key, id - 1);
                setChoice (*p.scale, 0);   // Maggiore: le armonie usano le note della scala, uguali per la relativa minore
            };
            syncSongKey();
            harmBox = &combo (*a.harmony); harmBox->setTooltip ("Che accordo costruire sopra/sotto la melodia cantata: le note dell'accordo seguono da sole la tua voce.");
            waveBox = &combo (*a.wave);    waveBox->setTooltip ("Timbro del sintetizzatore interno che fa da portante (Supersaw = il classico suono pieno da vocoder).");
            big = { &knob (*a.retune, "Retune"), &knob (*a.mix, "Mix"), &knob (*a.formant, "Formante") };
            big[0]->setTooltip ("Quanto in fretta l'accordo segue la melodia: 0 = salto netto (robotico), 15-40 ms = scorrevole, oltre = glide.");
            big[1]->setTooltip ("Quanto effetto mescolare alla tua voce (dry/wet). 0% = solo voce, 50% = voce + armonie, 100% = solo vocoder.");
            big[2]->setTooltip (juce::String (u8"Sposta le formanti del vocoder: negativo = voce pi\u00f9 scura e grande, positivo = pi\u00f9 chiara e piccola."));
            big[0]->getProperties().set ("bq.big", true);
            big[1]->getProperties().set ("bq.big", true);
            row1 = { &knob (*a.octave, "Ottava"), &knob (*a.detune, "Detune"), &knob (*a.voices, "Voci per nota"), &knob (*a.width, "Larghezza"), &knob (*a.outGain, "Uscita") };
            presetBox.addItem ("Predefinito", 1);
            presetBox.addItem ("Headlights (coro vocoder a scatto)", 2);
            presetBox.addItem ("Stan SB (accordi pieni e aperti, mono, in primo piano)", 3);
            presetBox.setSelectedId (a.getCurrentProgram() + 1, dontSendNotification);
            presetBox.setTooltip (juce::String (u8"Suoni pronti. Headlights: coro del vocoder a scatto sotto la melodia. Stan SB: accordi pieni e aperti, mono. "
                                  u8"Poi scegli solo la tonalit\u00e0 della canzone e regola il Mix. Per la voce intonata come nei brani, metti l'autotune prima del vocoder."));
            presetBox.onChange = [this] { p.setCurrentProgram (presetBox.getSelectedId() - 1); };
            addAndMakeVisible (presetBox);
            row2 = { &knob (*a.bands, "Bande"), &knob (*a.attack, "Attacco"), &knob (*a.release, "Rilascio"), &knob (*a.sibilance, "Sibilanti"), &knob (*a.noise, "Rumore portante"),
                     &knob (*a.lowCut, "Taglio bassi"), &knob (*a.presence, "Presenza"), &knob (*a.chordHold, "Tieni accordo") };
            row1[0]->setTooltip (juce::String (u8"Sposta tutto l'accordo di ottave (-1 = pi\u00f9 grave e profondo)."));
            row1[1]->setTooltip (juce::String (u8"Quanto sono stonate tra loro le voci del Supersaw: pi\u00f9 alto = suono pi\u00f9 largo e corale."));
            row1[2]->setTooltip (juce::String (u8"Quanti oscillatori per ogni nota dell'accordo (pi\u00f9 voci = pi\u00f9 pieno, un po' pi\u00f9 di CPU)."));
            row1[3]->setTooltip ("Apertura stereo delle note dell'accordo (solo tracce stereo).");
            row1[4]->setTooltip ("Volume in uscita (0 dB = invariato).");
            row2[0]->setTooltip (juce::String (u8"Numero di bande del vocoder: poche = robotico e scuro, tante = pi\u00f9 intelligibile."));
            row2[1]->setTooltip ("Quanto in fretta le bande seguono la voce (attacco).");
            row2[2]->setTooltip (juce::String (u8"Quanto in fretta le bande si spengono: alto = scia pi\u00f9 lunga e morbida."));
            row2[3]->setTooltip ("Lascia passare le S e le consonanti della voce vera, per capire meglio le parole.");
            row2[5]->setTooltip (juce::String (u8"Toglie i bassi dall'effetto (non dalla voce): pi\u00f9 alto = vocoder pi\u00f9 leggero e in primo piano."));
            row2[6]->setTooltip (juce::String (u8"Spinge (o toglie) la zona 1-4 kHz dell'effetto: pi\u00f9 alto = vocoder pi\u00f9 presente e tagliente nel mix."));
            row2[4]->setTooltip ("Rumore nella portante sulle consonanti (sulle parti non intonate).");
            row2[7]->setTooltip (juce::String (u8"Tiene fermo l'accordo finch\u00e9 la melodia resta sulle sue note: armonia stabile, niente cambi a ogni sillaba."));
            resized();
        }
        void resized() override
        {
            auto all = content();
            auto top = all.removeFromTop (306);
            auto r = splitOrb (top, 306);
            // il vocoder ha un display tutto suo (ruota delle note + anello delle bande) al posto della sfera
            wheelArea = orbArea;
            hideOrb();
            auto bigR = r.removeFromTop (166);
            const int bw = bigR.getWidth();
            auto put = [&] (int i, int cx, int d, int w) { placeKnob (*big[(size_t) i], EditorArt::knobCell (*big[(size_t) i], cx, bigR.getBottom(), d, w)); };
            put (0, bigR.getX() + bw * 18 / 100, 140, bw * 36 / 100);
            put (1, bigR.getRight() - bw * 18 / 100, 140, bw * 36 / 100);
            put (2, bigR.getCentreX(), 100, bw * 28 / 100);
            r.removeFromTop (4);
            placeKnobs (row1, r, 106);
            sections.clearQuick();
            all.removeFromTop (10);
            auto strip = all.removeFromTop (74);
            strip = strip.reduced (0, 9);
            const int cw = (strip.getWidth() - 3 * 12) / 4;
            auto cell = [&] (ComboBox* c, Rectangle<int>& lab)
            {
                auto x = strip.removeFromLeft (cw);
                strip.removeFromLeft (12);
                lab = x.removeFromTop (20).withLeft (x.getX() - 8);   // il nome si disegna 10 px piu' a destra
                c->setBounds (x.withHeight (34));
            };
            cell (&presetBox, presetLab); cell (keyBox, keyLab); cell (harmBox, harmLab); cell (waveBox, waveLab);
            all.removeFromTop (10);
            auto low = all.removeFromTop (112);
            voicePanel = low;
            {
                auto lr = low.reduced (8, 0);
                const int kw = lr.getWidth() / (int) row2.size();
                for (auto* s : row2) placeKnob (*s, lr.removeFromLeft (kw).withSizeKeepingCentre (96, low.getHeight()));
            }
            all.removeFromTop (10);
            auto bottom = all.removeFromTop (166);
            const auto kb = bottom.removeFromLeft (548);
            kbPanel = kb.expanded (8, 0);   // con l'alone del tasto acceso
            bottom.removeFromLeft (10);
            barsPanel = bottom;
            kbArea = kb.reduced (0, 10).withTrimmedTop (28);
            info = kb.reduced (2, 0).withTrimmedTop (6).withHeight (20);
            barsArea = barsPanel.withTrimmedLeft (12).reduced (0, 10).withTrimmedTop (22);
        }
        // ---------------------------------------------------------- tastiera: 4 ottave, note dell'accordo accese
        static bool isBlack (int k) { k = ((k % 12) + 12) % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }
        static constexpr int kbLow = 36, kbHigh = 84;   // C2 .. C6
        Rectangle<float> keyRect (int m) const
        {
            int whites = 0; for (int i = kbLow; i < kbHigh; ++i) if (! isBlack (i)) ++whites;
            const float ww = (float) kbArea.getWidth() / (float) whites;
            int wi = 0; for (int i = kbLow; i < m; ++i) if (! isBlack (i)) ++wi;
            const float x0 = (float) kbArea.getX(), y0 = (float) kbArea.getY(), h = (float) kbArea.getHeight();
            if (! isBlack (m)) return { x0 + wi * ww + 0.5f, y0, ww - 1.0f, h };
            const float bw = ww * 0.6f;
            return { x0 + wi * ww - bw * 0.5f, y0, bw, h * 0.6f };
        }
        static Colour vocA() { return EditorArt::measure(); }   // accordo, melodia e bande sono misure: viola
        static String shortKey (int k)
        {
            static const char* en[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
            return en[((k % 12) + 12) % 12];
        }
        void paintWheel (Graphics& g)
        {
            using namespace Palette;
            const auto a = wheelArea.toFloat();
            const auto c = a.getCentre();
            float R = jmin (a.getWidth(), a.getHeight()) * 0.5f;
            const float it = introT();
            if (it < 1.0f)
            {
                const float u = jlimit (0.0f, 1.0f, (it - 0.1f) / 0.7f), c1 = 1.70158f, c3 = c1 + 1.0f;
                R *= jmax (0.001f, 1.0f + c3 * std::pow (u - 1.0f, 3.0f) + c1 * std::pow (u - 1.0f, 2.0f));
            }
            const float gl = glow(), ph = (float) animPhase, pi = MathConstants<float>::pi;
            // alone di fondo che pulsa con la voce, come la sfera degli altri effetti
            {
                ColourGradient halo (vocA().withAlpha (0.03f + 0.37f * gl), c.x, c.y, vocA().withAlpha (0.0f), c.x + R, c.y, true);
                halo.addColour (0.62, vocA().withAlpha (0.02f + 0.24f * gl));
                g.setGradientFill (halo);
                g.fillEllipse (Rectangle<float> (R * 2.0f, R * 2.0f).withCentre (c));
            }
            // guscio di polvere che gira piano
            {
                struct Dust { float a, r, s; };
                static const std::vector<Dust> dust = []
                {
                    std::vector<Dust> v; Random rnd (4242);
                    for (int i = 0; i < 420; ++i) v.push_back ({ 2.39996323f * (float) i, 0.58f + 0.30f * std::sqrt (rnd.nextFloat()), rnd.nextFloat() });
                    return v;
                }();
                const auto warm = Colour (0xfffff3ec);
                for (auto& q : dust)
                {
                    const float ang = q.a + ph * (0.05f + 0.07f * q.s), rr = R * q.r * (1.0f + 0.03f * gl * std::sin (ph * 4.0f + q.s * 40.0f)), sz = 0.8f + 1.1f * q.s;
                    g.setColour ((q.s > 0.7f ? EditorArt::measureLight() : warm).withAlpha ((0.10f + 0.34f * q.s) * (0.30f + 0.70f * gl)));
                    g.fillRect (c.x + std::sin (ang) * rr - sz * 0.5f, c.y - std::cos (ang) * rr - sz * 0.5f, sz, sz);
                }
            }
            // due archi continui come la sfera: ingresso a sinistra, uscita a destra
            {
                const float rr = R * 0.955f, tw = jmax (3.0f, R * 0.036f);
                auto pen = [] (float t) { return PathStrokeType (t, PathStrokeType::curved, PathStrokeType::rounded); };
                for (int side = 0; side < 2; ++side)
                {
                    const float v = jlimit (0.0f, 1.0f, side == 0 ? lvIn : lvOut), dir = side == 0 ? 1.0f : -1.0f;
                    const float start = pi + dir * 0.12f * pi, len = dir * 0.76f * pi;
                    Path track; track.addCentredArc (c.x, c.y, rr, rr, 0.0f, start, start + len, true);
                    g.setColour (Colour (0xff272324)); g.strokePath (track, pen (tw));
                    if (v < 0.01f) continue;
                    Path lit; lit.addCentredArc (c.x, c.y, rr, rr, 0.0f, start, start + len * v, true);
                    g.setColour (vocA().withAlpha (0.12f + 0.12f * gl)); g.strokePath (lit, pen (tw * 2.4f));
                    ColourGradient grad (Colour (0xff915861), 0.0f, c.y + rr, EditorArt::measureLight(), 0.0f, c.y - rr, false);
                    grad.addColour (0.5, vocA());
                    g.setGradientFill (grad); g.strokePath (lit, pen (tw));
                }
            }
            // corona delle bande: una sola forma fluida e speculare (bassi in alto, acuti in basso)
            const float r0 = R * 0.565f, len = R * 0.32f;
            {
                const int nb = jlimit (1, AutoVocoder::maxBands, p.activeBands.load()), n = nb * 2;
                auto pointAt = [&] (int i)
                {
                    const int j = i % n, b = j < nb ? j : n - 1 - j;
                    const float ang = pi * ((float) j + 0.5f) / (float) nb, rad = r0 + len * jmax (0.02f, bars[(size_t) b]);
                    return Point<float> (c.x + rad * std::sin (ang), c.y - rad * std::cos (ang));
                };
                Path crown;
                crown.startNewSubPath ((pointAt (0) + pointAt (n - 1)) * 0.5f);
                for (int i = 0; i < n; ++i) crown.quadraticTo (pointAt (i), (pointAt (i) + pointAt (i + 1)) * 0.5f);
                crown.closeSubPath();
                ColourGradient fill (vocA().withAlpha (0.55f), c.x, c.y, EditorArt::measureLight().withAlpha (0.95f), c.x + r0 + len, c.y, true);
                fill.addColour (r0 / (r0 + len), vocA().withAlpha (0.55f));
                fill.addColour ((r0 + len * 0.45f) / (r0 + len), vocA().withAlpha (0.75f));
                g.setGradientFill (fill);
                g.fillPath (crown);
                softCurve (g, crown, 1.8f, EditorArt::measureLight().withMultipliedAlpha (0.25f + 0.75f * jmin (1.0f, gl * 3.0f)), gl);
            }

            // ruota delle 12 note: scala accesa piano, accordo acceso forte e unito da un poligono, melodia bianca
            const float rw = R * 0.44f;
            const int mask = currentMask();
            int chordPc[AutoVocoder::maxNotes]; int npc = 0;
            for (auto& cn : p.chordNotes) { const int v = cn.load(); if (v >= 0) { const int pc = v % 12; bool dup = false; for (int j = 0; j < npc; ++j) dup |= chordPc[j] == pc; if (! dup) chordPc[npc++] = pc; } }
            const bool voiced = p.voicing.load() > 0.3f;
            const int mel = p.melodyNote.load();
            auto posOf = [&] (int pc) { const float ang = (float) pc / 12.0f * MathConstants<float>::twoPi; return c + Point<float> (std::sin (ang), -std::cos (ang)) * rw; };
            const auto disc = Rectangle<float> (r0 * 2.0f, r0 * 2.0f).withCentre (c);
            g.setGradientFill (ColourGradient (Colour (0xff262223), c.x - r0 * 0.3f, c.y - r0 * 0.5f, Colour (0xff0a0909), c.x + r0 * 0.7f, c.y + r0 * 0.9f, true));
            g.fillEllipse (disc);
            g.setColour (outline.interpolatedWith (vocA(), jmin (1.0f, gl * 1.5f))); g.drawEllipse (disc.reduced (0.8f), 1.6f);
            if (voiced && npc >= 2)
            {
                std::sort (chordPc, chordPc + npc);
                Path poly;
                for (int j = 0; j < npc; ++j) { const auto q = posOf (chordPc[j]); if (j == 0) poly.startNewSubPath (q); else poly.lineTo (q); }
                poly.closeSubPath();
                g.setGradientFill (ColourGradient (vocA().withAlpha (0.45f), c.x, c.y - rw, vocA().withAlpha (0.20f), c.x, c.y + rw, false));
                g.fillPath (poly);
                PluginLook::glowCurve (g, poly, 2.0f, EditorArt::measureLight(), gl);
            }
            for (int pc = 0; pc < 12; ++pc)
            {
                const auto q = posOf (pc);
                bool inChord = false; for (int j = 0; j < npc; ++j) inChord |= chordPc[j] == pc;
                inChord &= voiced;
                const bool isMel = voiced && mel >= 0 && mel % 12 == pc;
                const bool inScale = ((mask >> pc) & 1) != 0;
                const float rr = isMel ? 14.0f : inChord ? 12.5f : inScale ? 11.0f : 3.0f;
                if (inChord || isMel)
                {
                    const float pulse = isMel ? 1.0f + 0.25f * std::sin (ph * 9.0f) : 1.0f;
                    g.setGradientFill (ColourGradient ((isMel ? Colours::white : EditorArt::measureLight()).withAlpha (0.7f * jmin (1.0f, 0.2f + gl * 1.5f)), q.x, q.y, vocA().withAlpha (0.0f), q.x + rr * 2.6f * pulse, q.y, true));
                    g.fillEllipse (Rectangle<float> (rr * 5.2f * pulse, rr * 5.2f * pulse).withCentre (q));
                }
                g.setColour (isMel ? Colours::white : inChord ? EditorArt::measureLight() : Colour (0xff3e3839));
                g.fillEllipse (Rectangle<float> (rr * 2.0f, rr * 2.0f).withCentre (q));
                if (inScale || inChord)
                {
                    g.setColour (isMel || inChord ? Colour (0xff221b1c) : text.withAlpha (0.88f));
                    g.setFont (numberFont (inChord || isMel ? 13.5f : 12.5f, true));
                    g.drawText (shortKey (pc), Rectangle<float> (30.0f, 14.0f).withCentre (q).toNearestInt(), Justification::centred);
                }
            }
            // centro: tonalita' in uso, su un velo scuro cosi' l'accordo non copre la scritta
            {
                const float rd = rw * 0.80f;
                ColourGradient veil (Colour (0xf00c0b0b), c.x, c.y, Colour (0x000b0910), c.x + rd, c.y, true);
                veil.addColour (0.62, Colour (0xd80c0b0b));
                g.setGradientFill (veil);
                g.fillEllipse (Rectangle<float> (rd * 2.0f, rd * 2.0f).withCentre (c));
            }
            const int ek = p.effectiveKey.load(), es = p.effectiveScale.load();
            const bool minorNow = es == 1 || es == 4 || es == 5;
            const int maj = minorNow ? (ek + 3) % 12 : ek;
            // la tonalita' la sceglie chi usa: arancio, come i comandi
            g.setColour (textDim);
            g.setFont (uiFont (12.5f));
            g.drawText (juce::String (u8"Tonalit\u00e0"), Rectangle<float> (120.0f, 14.0f).withCentre (c.translated (0.0f, -25.0f)).toNearestInt(), Justification::centred);
            g.setColour (accentLight);
            g.setFont (numberFont (36.0f, true));
            g.drawText (shortKey (maj), Rectangle<float> (120.0f, 34.0f).withCentre (c.translated (0.0f, -1.0f)).toNearestInt(), Justification::centred);
            g.setColour (text.withAlpha (0.75f));
            g.setFont (numberFont (15.5f, true));
            g.drawText (shortKey ((maj + 9) % 12) + "m", Rectangle<float> (120.0f, 18.0f).withCentre (c.translated (0.0f, 24.0f)).toNearestInt(), Justification::centred);
        }
        void paintExtra (Graphics& g) override
        {
            using namespace Palette;
            if (g.clipRegionIntersects (wheelArea)) paintWheel (g);
            EditorArt::quiet (g, voicePanel);
            g.setColour (text.withAlpha (0.85f));
            g.setFont (uiFont (13.0f));
            g.drawText ("Preset", presetLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText (juce::String (u8"Tonalit\u00e0 della canzone"), keyLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("Armonia", harmLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("Portante", waveLab.withTrimmedLeft (10), Justification::centredLeft);

            if (g.clipRegionIntersects (kbPanel))   paintKeyboard (g);
            if (g.clipRegionIntersects (barsPanel)) paintBands (g);
        }
        void paintKeyboard (Graphics& g)
        {
            using namespace Palette;
            int chord[AutoVocoder::maxNotes]; int nc = 0;
            for (auto& c : p.chordNotes) { const int v = c.load(); if (v >= 0) chord[nc++] = v; }
            const bool voiced = p.voicing.load() > 0.3f;
            const int mel = p.melodyNote.load();
            const float gl = glow();
            const int scaleMask = currentMask();
            for (int pass = 0; pass < 2; ++pass)
                for (int m = kbLow; m < kbHigh; ++m)
                {
                    const bool black = isBlack (m);
                    if (black != (pass == 1)) continue;
                    bool inChord = false; for (int i = 0; i < nc; ++i) inChord |= voiced && chord[i] == m;   // in silenzio la tastiera resta spenta
                    const bool inScale = ((scaleMask >> (m % 12)) & 1) != 0, isMel = m == mel && voiced;
                    const auto r = keyRect (m);
                    // stessi tasti di vetro dell'autotune: scala chiara, accordo acceso, melodia quasi bianca
                    PitchCorrectorEditor::glassKey (g, r, black, inScale || inChord || isMel, 0.0f, inChord || isMel, isMel, false, voiced ? gl : 0.0f, 3.0f);
                    if (! black && m % 12 == 0)
                    {
                        g.setColour (inChord || isMel ? Colour (0xff221b1c) : text.withAlpha (0.75f));
                        g.setFont (numberFont (12.0f, true));
                        g.drawText ("C" + String (m / 12 - 1), r.withTrimmedBottom (9.0f).expanded (3.0f, 0.0f).toNearestInt(), Justification::centredBottom);
                    }
                }
            // nota cantata: segno sopra la tastiera nella posizione esatta (anche tra due tasti)
            const float det = p.detectedNote.load();
            if (det >= kbLow && det < kbHigh)
            {
                const int m0 = (int) std::floor (det);
                const auto a = keyRect (m0), b = keyRect (jmin (kbHigh - 1, m0 + 1));
                const float x = a.getCentreX() + (b.getCentreX() - a.getCentreX()) * (det - (float) m0);
                g.setColour (Colours::white.withAlpha (0.9f));
                Path tri; tri.addTriangle (x - 5.0f, (float) kbArea.getY() - 9.0f, x + 5.0f, (float) kbArea.getY() - 9.0f, x, (float) kbArea.getY() - 2.0f);
                g.fillPath (tri);
            }
            // riga informativa: nota e accordo (la tonalita' e' gia' nella ruota)
            auto line = info;
            const Font lab (uiFont (13.0f)), val (numberFont (14.0f, true));
            auto put = [&] (const String& t, const Font& f, Colour c, int gap)
            {
                const int w = (int) std::ceil (GlyphArrangement::getStringWidth (f, t)) + 1;
                g.setFont (f); g.setColour (c);
                g.drawText (t, line.removeFromLeft (w), Justification::centredLeft);
                line.removeFromLeft (gap);
            };
            if (det < 0.0f && ! (nc > 0 && voiced)) { put ("Canta per accendere l'accordo", lab, textDim, 0); return; }
            put ("Nota", lab, textDim, 7);
            put (det >= 0.0f ? PitchCorrector::noteName (det) : String(), val, Colours::white, 18);
            if (nc > 0 && voiced)
            {
                put ("Accordo", lab, textDim, 7);
                std::sort (chord, chord + nc);
                String s;
                for (int i = 0; i < nc; ++i) s << (i > 0 ? "  " : "") << PitchCorrector::noteName ((float) chord[i]);
                put (s, val, EditorArt::measureLight(), 0);
            }
        }
        /** Come glowCurve ma con due passate invece di tre: questa finestra ne ridisegna diverse a ogni fotogramma. */
        static void softCurve (Graphics& g, const Path& c, float thick, Colour col, float gl)
        {
            g.setColour (col.withMultipliedAlpha (0.16f + 0.14f * gl)); g.strokePath (c, PathStrokeType (thick * 3.6f));
            g.setColour (col.brighter (0.15f + 0.2f * gl)); g.strokePath (c, PathStrokeType (thick));
        }
        /** Bande del vocoder come un'unica onda fluida che segue la voce, con la scia dei picchi. */
        void paintBands (Graphics& g)
        {
            using namespace Palette;
            const auto head = barsPanel.withTrimmedLeft (12).withTrimmedTop (6).withHeight (20);
            g.setColour (textDim);
            g.setFont (uiFont (13.0f));
            g.drawText ("Bassi", head, Justification::centredLeft);
            g.drawText ("Acuti", head, Justification::centredRight);
            const auto plot = barsArea.toFloat();
            g.setColour (outline.withAlpha (0.7f)); g.fillRect (plot.withTop (plot.getBottom() - 1.0f));
            const int nb = jlimit (1, AutoVocoder::maxBands, p.activeBands.load());
            const float bwid = plot.getWidth() / (float) nb, base = plot.getBottom() - 2.0f, h = plot.getHeight() - 5.0f;
            auto wave = [&] (const std::array<float, AutoVocoder::maxBands>& v)
            {
                auto at = [&] (int i) { return Point<float> (plot.getX() + ((float) i + 0.5f) * bwid, base - h * jlimit (0.0f, 1.0f, v[(size_t) i])); };
                // Bezier quadratiche per i punti medi, come gli spettri degli altri effetti: niente spigoli ne' gradini
                Path w; auto prev = at (0);
                w.startNewSubPath (plot.getX(), prev.y);
                for (int i = 1; i < nb; ++i)
                {
                    const auto cur = at (i);
                    w.quadraticTo (prev, (prev + cur) * 0.5f);
                    prev = cur;
                }
                w.quadraticTo (prev, { plot.getRight(), prev.y });
                return w;
            };
            const auto top = wave (bars);
            Path body (top);
            body.lineTo (plot.getRight(), plot.getBottom()); body.lineTo (plot.getX(), plot.getBottom()); body.closeSubPath();
            ColourGradient grad (Colour (0xff915861).withAlpha (0.35f), 0, plot.getBottom(), EditorArt::measureLight(), 0, plot.getY(), false);
            grad.addColour (0.55, vocA().withAlpha (0.85f));
            g.setGradientFill (grad);
            g.fillPath (body);
            g.setColour (Colours::white.withAlpha (0.38f));
            g.strokePath (wave (peaks), PathStrokeType (1.2f));
            // in silenzio la linea si abbassa di luce insieme alle bande
            float mx = 0.0f; for (int i = 0; i < nb; ++i) mx = jmax (mx, bars[(size_t) i]);
            softCurve (g, top, 2.0f, EditorArt::measureLight().withMultipliedAlpha (jmin (1.0f, mx * 4.0f)), glow());
        }
        int currentMask() const
        {
            const int k = p.effectiveKey.load(), sc = p.effectiveScale.load();
            static const int masks[6] = { 0xAB5, 0x5AD, 0xFFF, 0x295, 0x4A9, 0x4E9 };   // relativi alla tonica (bit 0 = tonica)
            const int m = masks[jlimit (0, 5, sc)];
            return ((m << k) | (m >> (12 - k))) & 0xFFF;
        }
        static String songKeyName (int k)
        {
            static const char* en[12] = { "C", "C# / Db", "D", "D# / Eb", "E", "F", "F# / Gb", "G", "G# / Ab", "A", "A# / Bb", "B" };
            const int r = (k + 9) % 12;   // relativa minore
            return String (en[k]) + " major  =  " + en[r] + " minor";
        }
        static void setChoice (AudioParameterChoice& c, int idx)
        {
            if (c.getIndex() == idx) return;
            c.beginChangeGesture(); c.setValueNotifyingHost (c.convertTo0to1 ((float) idx)); c.endChangeGesture();
        }
        void syncSongKey()
        {
            const int k = p.key->getIndex(), sc = p.scale->getIndex();
            const bool minor = sc == 1 || sc == 4 || sc == 5;
            const int id = ((k + (minor ? 3 : 0)) % 12) + 1;
            if (songKey.getSelectedId() != id) songKey.setSelectedId (id, dontSendNotification);
        }
        void repaintChanged() override
        {
            syncSongKey();
            if (presetBox.getSelectedId() != p.getCurrentProgram() + 1) presetBox.setSelectedId (p.getCurrentProgram() + 1, dontSendNotification);
            keyboardChanged();
        }
        void audioChanged() override
        {
            // le barre salgono subito e scendono morbide; il picco resta un attimo e poi cade
            const int nb = jlimit (1, AutoVocoder::maxBands, p.activeBands.load());
            const float steps = frameDt * 60.0f, up = 1.0f - std::pow (0.4f, steps), down = 1.0f - std::pow (0.88f, steps);
            for (int i = 0; i < nb; ++i)
            {
                const float lv = p.bandLevels[(size_t) i].load();
                const float db = Decibels::gainToDecibels (lv * 4.0f, -60.0f);
                const float v = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                auto& b = bars[(size_t) i];
                b += (v - b) * (v > b ? up : down);
                auto& pk = peaks[(size_t) i];
                if (b >= pk) { pk = b; hold[(size_t) i] = 20.0f; }
                else if (hold[(size_t) i] > 0.0f) hold[(size_t) i] -= steps;
                else pk = jmax (0.0f, pk - 0.012f * steps);
            }
            repaint (barsPanel);
            repaint (wheelArea);
            keyboardChanged();
        }
        /** Tastiera e riga di testo: ridisegnate solo quando cambia qualcosa, anche senza audio (scala scelta dal menu). */
        void keyboardChanged()
        {
            int sig = currentMask() * 17 + p.melodyNote.load() * 31 + (int) std::round (p.detectedNote.load() * 8.0f) + (p.voicing.load() > 0.3f ? 7777 : 0) + p.effectiveKey.load() * 131 + p.effectiveScale.load() * 1009;
            for (auto& c : p.chordNotes) sig = sig * 7 + c.load();
            if (sig != lastSig) { lastSig = sig; repaint (kbPanel); repaint (wheelArea); }
        }
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            if (keyLab.contains (m))   return keyBox->getTooltip();
            if (presetLab.contains (m)) return presetBox.getTooltip();
            if (harmLab.contains (m))  return harmBox->getTooltip();
            if (waveLab.contains (m))  return waveBox->getTooltip();
            if (kbPanel.contains (m))
                return juce::String (u8"Le note accese sono quelle che il vocoder sta suonando: seguono da sole la melodia che canti. Il triangolo bianco indica l'intonazione esatta della voce; i tasti pi\u00f9 chiari sono le note della scala.");
            if (barsPanel.contains (m)) return "Quanto suona ogni banda del vocoder, dai bassi (sinistra) agli acuti (destra).";
            return {};
        }
    private:
        AutoVocoder& p;
        ComboBox songKey, presetBox;
        ComboBox *keyBox = nullptr, *harmBox = nullptr, *waveBox = nullptr;
        std::vector<Slider*> big, row1, row2;
        Rectangle<int> voicePanel, wheelArea, presetLab, keyLab, harmLab, waveLab, kbArea, barsArea, kbPanel, barsPanel, info;
        std::array<float, AutoVocoder::maxBands> bars {}, peaks {};
        std::array<float, AutoVocoder::maxBands> hold {};
        int lastSig = 0;
    };
    inline AudioProcessorEditor* AutoVocoder::createEditor()          { return new AutoVocoderEditor (*this); }

    //==============================================================================================
    // Colore retro: cassetta animata (bobine che girano con l'oscillazione), 7 moduli con la loro
    // manopola, pannello di dettaglio del modulo scelto (tutti i suoi controlli) e sezione master.
    class RetroColorEditor : public EditorBase, public TooltipClient
    {
    public:
        static Colour retroA() { return Colour (0xfff2546e); }   // ambra da nastro: il colore di Colore retro
        static Colour cream()  { return Colour (0xfff3c3cb); }

        explicit RetroColorEditor (RetroColor& r) : EditorBase (r, 1104, 736), p (r)
        {
            static const char* titles[7] = { "Rumore", "Oscillazione", "Distorsione", "Digitale", "Spazio", "Perdita", "Eco" };
            AudioParameterFloat* amts[7] = { r.noiseAmt, r.wobbleAmt, r.distortAmt, r.digitalAmt, r.spaceAmt, r.lossAmt, r.echoAmt };
            static const char* modTips[7] = {
                "Fruscio di nastro e vinile, ronzio e crepitii.",
                "Wow e flutter: l'intonazione che ondeggia come un nastro o un giradischi non perfetto.",
                "Saturazione analogica: valvole, nastro, cassetta, trasformatore e altri tipi.",
                "Riduzione di frequenza e di bit: il suono sgranato dei campionatori vecchi.",
                "Riverbero d'ambiente.",
                "Usura del nastro: perdita di alti, flutter veloce e buchi.",
                "Eco a nastro sincronizzata al tempo, con ripetizioni sporche." };
            for (int i = 0; i < 7; ++i)
            {
                mods[i].amt = &knob (*amts[i], titles[i]);
                mods[i].amt->setTooltip (String (modTips[i]) + " Clicca il nome del modulo per vedere tutti i suoi controlli.");
                mods[i].amt->addMouseListener (this, false);
                mods[i].amt->getProperties().remove ("bq.name");   // il nome e' gia' in testa alla scheda: manopola piu' grande
                mods[i].title = titles[i];
            }
            auto K = [&] (int m, AudioParameterFloat* prm, const char* name, const String& tip)
            {
                auto& s = knob (*prm, name); s.setTooltip (tip);
                mods[m].items.push_back ({ &s, nullptr, nullptr, {} });
            };
            auto C = [&] (int m, AudioParameterChoice* prm, const char* cap, const String& tip)
            {
                auto& c = combo (*prm); c.setTooltip (tip);
                mods[m].items.push_back ({ nullptr, &c, nullptr, cap });
            };
            auto T = [&] (int m, AudioParameterBool* prm, const char* text, const String& tip)
            {
                auto& t = toggle (*prm, text); t.setTooltip (tip);
                mods[m].items.push_back ({ nullptr, nullptr, &t, {} });
            };
            // Rumore
            K (0, r.noiseTone, "Tono", "Colore del fruscio: negativo = cupo, positivo = brillante.");
            K (0, r.noisePrePost, "Pre/Post", "0% = il rumore passa negli altri moduli, 100% = aggiunto alla fine.");
            K (0, r.noiseFollow, "Segue", "Quanto il rumore segue il volume del segnale.");
            K (0, r.noiseDuck, "Duck", "Abbassa il rumore quando suona il segnale.");
            K (0, r.noiseFlux, "Flux", "Variazioni casuali del livello del rumore.");
            K (0, r.noiseLo, "Taglio bassi", "Toglie i bassi dal rumore.");
            K (0, r.noiseHi, "Taglio alti", "Toglie gli acuti dal rumore.");
            // Oscillazione
            K (1, r.wowFlutter, "Wow/Flutter", "Bilancio tra ondulazione lenta (wow) e tremolio veloce (flutter).");
            K (1, r.wobbleRate, "Vel. wow", juce::String (u8"Velocit\u00e0 dell'ondulazione lenta."));
            K (1, r.flutterRate, "Vel. flutter", juce::String (u8"Velocit\u00e0 del tremolio veloce."));
            K (1, r.wobbleShape, "Forma", "Forma dell'onda di oscillazione.");
            K (1, r.wobbleWarp, "Deformazione", juce::String (u8"Asimmetria dell'oscillazione (sale e scende a velocit\u00e0 diverse)."));
            K (1, r.wobbleMix, "Mix", "Quanto segnale oscillato rispetto all'originale (sotto 100% = effetto chorus).");
            K (1, r.wobbleFlux, "Flux", juce::String (u8"Irregolarit\u00e0 casuale dell'oscillazione."));
            T (1, r.wobbleStereo, "Stereo", "Oscillazione diversa a sinistra e a destra.");
            // Distorsione
            C (2, r.distType, "Tipo", "Il carattere della saturazione.");
            K (2, r.distOverload, "Sovraccarico", juce::String (u8"Spinge di pi\u00f9 dentro la saturazione."));
            K (2, r.distMix, "Mix", "Quanto segnale saturato rispetto all'originale.");
            K (2, r.distFlux, "Flux", "Variazioni casuali della saturazione.");
            K (2, r.distLo, "Filtro basso", "Limite basso della banda che viene saturata.");
            K (2, r.distHi, "Filtro alto", "Limite alto della banda che viene saturata.");
            C (2, r.distFilterMode, "Filtro", "Focus: satura solo la banda scelta. Taglio: filtra il segnale saturato.");
            // Digitale
            K (3, r.digitalRateBits, "Frequenza/Bit", "Bilancio tra riduzione di frequenza (sgranato) e di bit (granuloso).");
            K (3, r.digitalSmooth, "Levigatura", "Ammorbidisce gli spigoli del suono digitale.");
            K (3, r.digitalSputter, "Batteria scarica", "Interruzioni e crepitii di un apparecchio con la batteria scarica.");
            K (3, r.digitalDrive, "Drive", "Spinge il segnale prima della conversione.");
            K (3, r.digitalMix, "Mix", "Quanto segnale digitale rispetto all'originale.");
            // Spazio
            K (4, r.spaceDecay, "Durata", "Lunghezza della coda del riverbero.");
            K (4, r.spacePreDelay, "Predelay", "Ritardo prima che parta il riverbero.");
            K (4, r.spaceWidth, "Larghezza", "Apertura stereo del riverbero.");
            K (4, r.spaceLo, "Taglio bassi", "Toglie i bassi dal riverbero.");
            K (4, r.spaceHi, "Taglio alti", "Toglie gli acuti dal riverbero.");
            K (4, r.spaceDuck, "Duck", "Abbassa il riverbero mentre suona il segnale.");
            // Perdita
            K (5, r.lossWearFlutter, "Usura/Flutter", "Bilancio tra usura del nastro (meno alti) e flutter veloce.");
            K (5, r.lossDropouts, "Buchi", "Cali improvvisi di volume, come un nastro rovinato.");
            K (5, r.lossFlutterRate, "Vel. flutter", juce::String (u8"Velocit\u00e0 del flutter dell'usura."));
            K (5, r.lossFlux, "Flux", juce::String (u8"Irregolarit\u00e0 casuale dell'usura."));
            T (5, r.lossStereo, "Usura stereo", "Usura diversa a sinistra e a destra.");
            // Eco
            C (6, r.echoSync, "Sincro", "Tempo dell'eco in note (segue il BPM; Libero = usa il Tempo in ms).");
            K (6, r.echoTime, "Tempo", "Tempo dell'eco in millisecondi (solo con Sincro su Libero).");
            K (6, r.echoFeedback, "Ripetizioni", "Quante ripetizioni (oltre 100% = autooscillazione).");
            K (6, r.echoLo, "Taglio bassi", "Toglie i bassi dalle ripetizioni.");
            K (6, r.echoHi, "Taglio alti", "Toglie gli acuti dalle ripetizioni.");
            K (6, r.echoWidth, "Larghezza", "Apertura stereo delle ripetizioni.");
            K (6, r.echoPingPong, "Ping-pong", "Ripetizioni che rimbalzano tra sinistra e destra.");
            K (6, r.echoDuck, "Duck", "Abbassa l'eco mentre suona il segnale.");
            K (6, r.echoFlux, "Flux", juce::String (u8"Irregolarit\u00e0 del nastro dell'eco."));
            K (6, r.echoDistort, "Saturazione", "Saturazione dentro le ripetizioni.");

            // master
            magnitude = &knob (*r.magnitude, juce::String (u8"Intensit\u00e0"));
            magnitude->getProperties().set ("bq.big", true);
            magnitude->setTooltip ("Quanto effetto in tutto, per tutti i moduli insieme: 0% = suono pulito, 100% = come regolato.");
            master = { &knob (*r.inGain, "Ingresso"), &knob (*r.outGain, "Uscita"), &knob (*r.compress, "Compressione"),
                       &knob (*r.inWidth, "Largh. ingresso"), &knob (*r.outWidth, "Larghezza") };
            master[0]->setTooltip (juce::String (u8"Guadagno prima dei moduli: pi\u00f9 alto = satura di pi\u00f9."));
            master[1]->setTooltip ("Guadagno in uscita.");
            master[2]->setTooltip ("Compressione finale: tiene insieme il suono come un nastro.");
            master[3]->setTooltip ("Larghezza stereo prima dei moduli.");
            master[4]->setTooltip ("Larghezza stereo in uscita.");
            eqRow = { &knob (*r.cutLo, "Taglio bassi"), &knob (*r.cutHi, "Taglio alti"), &knob (*r.tone, "Tono") };
            eqRow[0]->setTooltip ("Filtro passa-alto dell'EQ finale.");
            eqRow[1]->setTooltip ("Filtro passa-basso dell'EQ finale: il tipico suono ovattato.");
            eqRow[2]->setTooltip ("Tilt: inclina tutto lo spettro. Medi: spinge o scava la zona centrale.");
            eqOn = &toggle (*r.eqEnable, "EQ master");
            eqOn->setTooltip ("Accende o spegne tutta la sezione EQ (tagli e tono).");
            loMode = &combo (*r.cutLoMode); loMode->setTooltip ("Pendenza del taglio bassi.");
            hiMode = &combo (*r.cutHiMode); hiMode->setTooltip ("Pendenza del taglio alti.");
            toneMode = &combo (*r.toneMode); toneMode->setTooltip ("Tilt = inclina lo spettro, Medi = agisce sulle frequenze centrali.");
            select (2);
            resized();
        }

        void select (int m)
        {
            sel = jlimit (0, 6, m);
            for (int i = 0; i < 7; ++i)
                for (auto& it : mods[i].items)
                {
                    const bool v = i == sel;
                    if (it.s != nullptr) it.s->setVisible (v);
                    if (it.c != nullptr) it.c->setVisible (v);
                    if (it.t != nullptr) it.t->setVisible (v);
                }
            layoutDetail();
            repaint();
        }

        void resized() override
        {
            hideOrb();
            sections.clearQuick();
            auto all = content();
            auto top = all.removeFromTop (256);
            cassette = top.removeFromLeft (500);
            top.removeFromLeft (12);
            slabArea = top;
            // master: Intensita' grande a sinistra, le altre sei in una griglia 3 x 2
            auto t = top.reduced (14, 10);
            placeKnob (*magnitude, t.removeFromLeft (188).withSizeKeepingCentre (188, 210));
            t.removeFromLeft (6);
            auto grid3 = [this] (std::initializer_list<Slider*> ks, Rectangle<int> r)
            {
                const int w = r.getWidth() / 3;
                for (auto* s : ks) placeKnob (*s, r.removeFromLeft (w).withSizeKeepingCentre (98, r.getHeight()));
            };
            grid3 ({ master[0], master[1], master[2] }, t.removeFromTop (t.getHeight() / 2));
            grid3 ({ master[3], master[4], eqRow[2] }, t);
            all.removeFromTop (12);
            modRow = all.removeFromTop (150);
            const int gap = 12, cw = (modRow.getWidth() - gap * 6) / 7, rest = modRow.getWidth() - (cw * 7 + gap * 6);
            auto row = modRow;
            for (int i = 0; i < 7; ++i)
            {
                auto c = row.removeFromLeft (cw + (i < rest ? 1 : 0));
                row.removeFromLeft (gap);
                mods[i].col = c;
                mods[i].head = c.removeFromTop (32);
                placeKnob (*mods[i].amt, c.withTrimmedBottom (4).withSizeKeepingCentre (106, 114));
            }
            all.removeFromTop (12);
            detail = all.removeFromTop (138);
            all.removeFromTop (12);
            eqArea = all.removeFromTop (104);
            auto e = eqArea;
            eqOn->getProperties().set ("bq.left", true);
            eqOn->setBounds (e.removeFromLeft (128).withSizeKeepingCentre (128, 32));
            e.removeFromLeft (18);
            auto cell = [&] (Slider* s, ComboBox* c, Rectangle<int>& lab, int w)
            {
                if (s != nullptr) { placeKnob (*s, e.removeFromLeft (96).withSizeKeepingCentre (86, e.getHeight())); e.removeFromLeft (8); }
                auto cc = e.removeFromLeft (w).withSizeKeepingCentre (w, 54);
                e.removeFromLeft (20);
                lab = cc.removeFromTop (20);
                c->setBounds (cc.withHeight (34));
            };
            const int cwid = (e.getWidth() - 2 * 104 - 2 * 20) / 3;
            cell (eqRow[0], loMode, loLab, cwid);
            cell (eqRow[1], hiMode, hiLab, cwid);
            cell (nullptr, toneMode, toneLab, cwid);
            layoutDetail();
        }

        void layoutDetail()
        {
            if (detail.isEmpty()) return;
            auto r = detail.reduced (14, 8);
            auto& items = mods[sel].items;
            int fixed = 0, nk = 0;
            for (auto& it : items) { fixed += it.c != nullptr ? 186 : it.t != nullptr ? 140 : 0; nk += it.s != nullptr ? 1 : 0; }
            const int kw = nk > 0 ? jmin (124, (r.getWidth() - fixed) / nk) : 0;
            auto row = r.withSizeKeepingCentre (jmin (r.getWidth(), fixed + kw * nk), r.getHeight());
            capRects.clear();
            for (auto& it : items)
            {
                if (it.s != nullptr) placeKnob (*it.s, row.removeFromLeft (kw).withSizeKeepingCentre (jmin (kw - 2, 104), row.getHeight()));
                else if (it.c != nullptr)
                {
                    auto x = row.removeFromLeft (186).reduced (8, 0).withSizeKeepingCentre (170, 54);
                    capRects.push_back ({ x.removeFromTop (20), it.cap });
                    it.c->setBounds (x.withHeight (34));
                }
                else if (it.t != nullptr) it.t->setBounds (row.removeFromLeft (140).withSizeKeepingCentre (134, 32));
            }
        }

        void mouseDown (const MouseEvent& e) override
        {
            for (int i = 0; i < 7; ++i)
            {
                if (e.eventComponent == mods[i].amt) { if (sel != i) select (i); return; }
                if (e.eventComponent == this && mods[i].head.contains (e.getPosition())) { select (i); return; }
            }
        }

        void paintExtra (Graphics& g) override
        {
            using namespace Palette;
            if (g.clipRegionIntersects (cassette.expanded (4))) paintCassette (g);
            EditorArt::quiet (g, detail);
            // schede dei moduli: nome, quanto lavora (viola) e luce della scelta
            for (int i = 0; i < 7; ++i)
            {
                if (! g.clipRegionIntersects (mods[i].col.withTrimmedBottom (-10))) continue;
                const auto c = mods[i].col.toFloat();
                const bool on = i == sel;
                if (! on) EditorArt::quiet (g, mods[i].col);
                else
                {
                    g.setGradientFill (ColourGradient (accent.withAlpha (0.20f), 0, c.getY(), accent.withAlpha (0.05f), 0, c.getBottom(), false));
                    g.fillRoundedRectangle (c, 8.0f);
                    Sangue::dried (g, c, 4.6f, 8.0f, 0.95f, 3.8f);
                    g.setColour (accent.withAlpha (0.75f)); g.drawRoundedRectangle (c.reduced (0.7f), 7.5f, 1.3f);
                    // linguetta che unisce la scheda al pannello dei suoi controlli
                    Path tri; const float x = c.getCentreX(), y = c.getBottom() + 1.0f;
                    tri.addTriangle (x - 8.0f, y, x + 8.0f, y, x, y + 8.0f);
                    g.setColour (accent); g.fillPath (tri);
                }
                const auto h = mods[i].head.toFloat();
                g.setColour (on ? Colours::white : text.withAlpha (0.78f));
                g.setFont (EditorArt::titleFont (14.0f));
                g.drawText (mods[i].title, h.withTrimmedLeft (13.0f).withHeight (24.0f).toNearestInt(), Justification::centredLeft);
                const auto bar = Rectangle<float> (h.getX() + 13.0f, h.getY() + 25.0f, h.getWidth() - 26.0f, 5.0f);
                EditorArt::measureBar (g, bar, 0.0f, glide (bar, moduleBar (i)));
            }
            // pannello di dettaglio
            g.setColour (text.withAlpha (0.85f)); g.setFont (uiFont (13.0f));
            for (auto& cr : capRects) g.drawText (cr.second, cr.first.withTrimmedLeft (10), Justification::centredLeft);
            // EQ master
            g.drawText ("Pendenza bassi", loLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("Pendenza alti", hiLab.withTrimmedLeft (10), Justification::centredLeft);
            g.drawText ("Modo del tono", toneLab.withTrimmedLeft (10), Justification::centredLeft);
        }

        // geometria della cassetta, relativa al suo angolo in alto a sinistra
        struct Tape { Rectangle<float> body, label, win; Point<float> c1, c2; float pack; };
        Tape tape() const
        {
            Tape t;
            t.body = Rectangle<float> (0.0f, 0.0f, (float) cassette.getWidth(), (float) cassette.getHeight()).reduced (1.0f);
            t.label = t.body.reduced (16.0f, 0.0f).withTrimmedTop (16.0f).withHeight (194.0f);
            t.win = t.label.withTrimmedTop (56.0f).withTrimmedBottom (20.0f).reduced (t.label.getWidth() * 0.13f, 0.0f);
            const float h = t.win.getHeight();
            t.c1 = { t.win.getX() + h * 0.62f, t.win.getCentreY() };
            t.c2 = { t.win.getRight() - h * 0.62f, t.win.getCentreY() };
            t.pack = h * 0.42f;
            return t;
        }
        /** Parti ferme della cassetta (guscio, etichetta, finestra, nastro): disegnate una volta sola e tenute in memoria. */
        void paintTapeShell (Graphics& g, const Tape& t)
        {
            using namespace Palette;
            const auto ink = Colour (0xff291b1d);
            // guscio di plastica scura con riflesso in alto
            g.setGradientFill (ColourGradient (Colour (0xff322d2e), t.body.getX(), t.body.getY(), Colour (0xff121011), t.body.getX(), t.body.getBottom(), false));
            g.fillRoundedRectangle (t.body, 14.0f);
            g.setTiledImageFill (PluginLook::noiseTexture(), 0, 0, 0.4f);
            g.fillRoundedRectangle (t.body, 14.0f);
            Sangue::dried (g, t.body, 4.6f, 14.0f, 0.95f, 3.8f);
            g.setColour (outline); g.drawRoundedRectangle (t.body.reduced (0.5f), 14.0f, 1.0f);
            // etichetta di carta con tre righe di colore (ambra, arancio, viola)
            g.setGradientFill (ColourGradient (Colour (0xffe8c8cd), t.label.getX(), t.label.getY(), Colour (0xffa5636e), t.label.getRight(), t.label.getBottom(), false));
            g.fillRoundedRectangle (t.label, 7.0f);
            g.setTiledImageFill (PluginLook::noiseTexture(), 0, 0, 0.6f);
            g.fillRoundedRectangle (t.label, 7.0f);
            auto s = t.label.withTrimmedTop (18.0f);
            g.setColour (retroA());   g.fillRect (s.withHeight (8.0f));
            g.setColour (Colour (0xffe02e4c)); g.fillRect (s.withTrimmedTop (10.0f).withHeight (5.0f));
            g.setColour (Colour (0xffa36c75)); g.fillRect (s.withTrimmedTop (17.0f).withHeight (3.0f));
            // finestra di vetro fume' con le due bobine di nastro
            const float rad = t.win.getHeight() * 0.5f;
            g.setColour (ink.withAlpha (0.35f)); g.fillRoundedRectangle (t.win.expanded (2.0f), rad + 2.0f);
            g.setGradientFill (ColourGradient (Colour (0xff080707), 0, t.win.getY(), Colour (0xff1c1a1a), 0, t.win.getBottom(), false));
            g.fillRoundedRectangle (t.win, rad);
            auto pack = [&] (Point<float> c, float r)
            {
                g.setGradientFill (ColourGradient (Colour (0xff6b2632), c.x - r * 0.4f, c.y - r * 0.6f, Colour (0xff261518), c.x + r * 0.7f, c.y + r * 0.8f, true));
                g.fillEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));
                g.setColour (Colours::white.withAlpha (0.05f));
                for (float k = 0.72f; k < 0.99f; k += 0.09f) g.drawEllipse (Rectangle<float> (r * 2.0f * k, r * 2.0f * k).withCentre (c), 0.7f);
            };
            const float r1 = t.pack, r2 = t.pack * 0.74f;
            g.setColour (Colour (0xff5a202a));
            g.drawLine (t.c1.x, t.c1.y + r1 - 0.8f, t.c2.x, t.c2.y + r2 - 0.8f, 1.8f);   // nastro teso tra le bobine
            pack (t.c1, r1); pack (t.c2, r2);
            Path glass; glass.addRoundedRectangle (t.win, rad);
            {
                Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (glass);
                Path shine; const float x = t.win.getCentreX();
                shine.addQuadrilateral (x - 34.0f, t.win.getY(), x + 14.0f, t.win.getY(), x - 14.0f, t.win.getBottom(), x - 62.0f, t.win.getBottom());
                shine.addQuadrilateral (x + 26.0f, t.win.getY(), x + 36.0f, t.win.getY(), x + 8.0f, t.win.getBottom(), x - 2.0f, t.win.getBottom());
                g.setColour (Colours::white.withAlpha (0.055f)); g.fillPath (shine);
            }
            g.setColour (Colours::white.withAlpha (0.10f)); g.strokePath (glass, PathStrokeType (1.0f));
        }
        void paintCassette (Graphics& g)
        {
            using namespace Palette;
            const auto t = tape();
            const float gl = glow(), it = introT();
            const auto place = cassette.toFloat();
            const float zoom = it < 1.0f ? 0.9f + 0.1f * it : 1.0f;
            Graphics::ScopedSaveState outer (g);
            g.addTransform (AffineTransform::translation (place.getX(), place.getY()).scaled (zoom, zoom, place.getCentreX(), place.getCentreY()));
            const float sc = jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor() / zoom);
            if (shell.isNull() || cacheLost (shell) || std::abs (sc - shellScale) > 0.01f || shellSize != cassette.withZeroOrigin())
            {
                shellScale = sc; shellSize = cassette.withZeroOrigin();
                shell = cachedImage (Image::ARGB, jmax (1, roundToInt (place.getWidth() * sc)), jmax (1, roundToInt (place.getHeight() * sc)), true);
                Graphics sg (shell);
                sg.addTransform (AffineTransform::scale (sc));
                paintTapeShell (sg, t);
            }
            g.setOpacity (1.0f);
            g.drawImageTransformed (shell, AffineTransform::scale (1.0f / shellScale));
            if (gl > 0.02f)
            {
                // bordo caldo che respira con il segnale
                g.setColour (accent.withAlpha (0.10f * gl)); g.drawRoundedRectangle (t.body.reduced (2.0f), 12.0f, 5.0f);
                g.setColour (accentLight.withAlpha (0.45f * gl)); g.drawRoundedRectangle (t.body.reduced (0.5f), 14.0f, 1.2f);
                g.setGradientFill (ColourGradient (accent.withAlpha (0.30f * gl), t.win.getCentreX(), t.win.getCentreY(), accent.withAlpha (0.0f), t.win.getCentreX() + t.win.getWidth() * 0.42f, t.win.getCentreY(), true));
                g.fillRoundedRectangle (t.win, t.win.getHeight() * 0.5f);
            }
            // mozzi che girano
            const float r0 = t.pack * 0.50f;
            Path teeth;
            for (int k = 0; k < 6; ++k)
            {
                Path one; one.addRoundedRectangle (-1.7f, -r0 * 0.74f, 3.4f, r0 * 0.34f, 1.4f);
                teeth.addPath (one, AffineTransform::rotation ((float) k * MathConstants<float>::twoPi / 6.0f));
            }
            auto reel = [&] (Point<float> c, float ang)
            {
                const auto hub = Rectangle<float> (r0 * 2.0f, r0 * 2.0f).withCentre (c);
                g.setGradientFill (ColourGradient (Colour (0xfffff3ec), 0, hub.getY(), Colour (0xffc98490), 0, hub.getBottom(), false));
                g.fillEllipse (hub);
                g.setColour (Colour (0xff0d0c0c)); g.fillEllipse (hub.reduced (r0 * 0.28f));
                g.setColour (cream());
                g.fillPath (teeth, AffineTransform::rotation (ang).translated (c.x, c.y));
            };
            reel (t.c1, reelAng); reel (t.c2, reelAng * 1.3f);
            // compressione e saturazione finale
            const auto foot = Rectangle<float> (t.label.getX() + 2.0f, t.body.getBottom() - 34.0f, t.label.getWidth() - 4.0f, 20.0f);
            const bool clip = p.clipAmount.load() > 0.05f;
            EditorArt::mixedLine (g, foot, { { "Compressione  ", false, textDim }, { String (p.compGainDb.load(), 1) + " dB", true, EditorArt::measureLight() } }, Justification::centredLeft);
            g.setFont (uiFont (13.0f)); g.setColour (clip ? danger.brighter (0.4f) : textDim);
            g.drawText ("Clip", foot.withTrimmedRight (18.0f).toNearestInt(), Justification::centredRight);
            drawLed (g, Rectangle<float> (8.0f, 8.0f).withCentre ({ foot.getRight() - 6.0f, foot.getCentreY() + 0.5f }), clip, danger);
        }
        Rectangle<int> headStrip() const { return modRow.withHeight (32); }
        /** Quanto lavora un modulo; in silenzio zero (l'oscillazione si muove anche senza segnale). */
        float moduleBar (int i) const { return jlimit (0.0f, 1.0f, p.moduleLevel (i)) * jmin (1.0f, glow() * 8.0f); }

        void repaintChanged() override
        {
            // durante l'apertura la cassetta si ingrandisce; poi solo quando cambia quello che mostra (con l'audio ci pensa audioChanged)
            const float now[] { std::round (p.compGainDb.load() * 10.0f), p.clipAmount.load() > 0.05f ? 1.0f : 0.0f };
            if (introT() < 1.3f || now[0] != lastFoot[0] || now[1] != lastFoot[1]) { lastFoot[0] = now[0]; lastFoot[1] = now[1]; repaint (cassette); }
            float bars = 0.0f;
            for (int i = 0; i < 7; ++i) bars += std::round (moduleBar (i) * 200.0f) * (float) (1 + i * 211);
            if (bars != lastBars) { lastBars = bars; repaint (headStrip()); }
        }
        void audioChanged() override
        {
            // bobine: girano con la velocita' del nastro, che ondeggia con l'oscillazione
            const double now = Time::getMillisecondCounterHiRes();
            const float dt = lastT > 0.0 ? (float) jmin (0.1, (now - lastT) * 0.001) : 0.0f;
            lastT = now;
            reelAng += dt * 2.2f * (1.0f + p.wobbleCents.load() * 0.02f);
            if (reelAng > 1000.0f) reelAng = std::fmod (reelAng, MathConstants<float>::twoPi);
            repaint (cassette);
            repaint (headStrip());
        }
        String getTooltip() override
        {
            const auto m = getMouseXYRelative();
            for (int i = 0; i < 7; ++i) if (mods[i].head.contains (m)) return "Clicca per vedere tutti i controlli del modulo " + mods[i].title + ". La barra mostra quanto lavora.";
            if (cassette.contains (m)) return "Le bobine girano con l'oscillazione del nastro. Sotto: compressione finale e saturazione (Clip).";
            return {};
        }
    private:
        struct Item { Slider* s; ComboBox* c; ToggleButton* t; String cap; };
        struct Module { Slider* amt = nullptr; String title; std::vector<Item> items; Rectangle<int> head, col; };
        RetroColor& p;
        Module mods[7];
        int sel = 2;
        Slider* magnitude = nullptr;
        std::vector<Slider*> master, eqRow;
        ToggleButton* eqOn = nullptr;
        ComboBox *loMode = nullptr, *hiMode = nullptr, *toneMode = nullptr;
        Rectangle<int> cassette, modRow, detail, eqArea, loLab, hiLab, toneLab;
        std::vector<std::pair<Rectangle<int>, String>> capRects;
        float reelAng = 0.0f, lastFoot[2] { -1.0f, -1.0f }, lastBars = -1.0f;
        Image shell;   // cassetta ferma in cache
        float shellScale = 0.0f;
        Rectangle<int> shellSize;
        double lastT = 0.0;
    };
    inline AudioProcessorEditor* RetroColor::createEditor()          { return new RetroColorEditor (*this); }

    //==============================================================================
    class LowControlEditor : public PanelEditor
    {
    public:
        explicit LowControlEditor (LowControl& l) : PanelEditor (l, 964, 472), p (l)
        {
            rows = { &knob (*l.compressBelow, "Comprimi sotto"), &knob (*l.threshold, "Soglia"), &knob (*l.lowGain, "Guadagno bassi"),
                     &knob (*l.enhanceFreq, "Freq. armoniche"), &knob (*l.enhance, "Armoniche"), &knob (*l.outGain, "Uscita") };
            toggles = { &toggle (*l.compOn, "Compressore"), &toggle (*l.enhOn, "Armoniche"), &toggle (*l.soloLow, "Solo bassi") };
            toggles[0]->setTooltip ("Tiene a bada i bassi troppo forti. Da spento non agisce nemmeno Guadagno bassi.");
            toggles[1]->setTooltip (juce::String (u8"Aggiunge armoniche ai bassi (enhancer), cos\u00ec si sentono anche su casse piccole."));
            toggles[2]->setTooltip ("Fa sentire solo i bassi, per regolarli meglio. Ricordati di spegnerlo.");
            rows[5]->setTooltip ("Volume dopo l'effetto (0 dB = invariato). Regolalo per avere lo stesso volume con l'effetto acceso e spento.");
            rows[0]->setTooltip ("Incrocio a 24 dB/ottava: sotto questa frequenza c'e' la banda bassa (compressa ed arricchita).");
            rows[1]->setTooltip ("Soglia del compressore dei bassi (rapporto 4:1, ginocchio duro, attacco 35 ms, rilascio 40 ms).");
            rows[2]->setTooltip ("Guadagno di compensazione del compressore: agisce solo con il compressore acceso.");
            rows[3]->setTooltip (juce::String (u8"Centro delle armoniche: frequenze basse = pi\u00f9 sub e peso, alte = armoniche che si sentono anche su casse piccole."));
            rows[4]->setTooltip (juce::String (u8"Quantit\u00e0 di armoniche (saturazione morbida) aggiunte alla banda bassa."));
            for (auto* t : toggles) t->getProperties().set ("bq.left", true);
            displayOverlay = [this] (Graphics& g, Rectangle<float> r, const std::function<float (float)>& xOf)
            {
                const float xe = xOf (p.enhanceFreq->get());
                paintBand (g, r, r.getX(), xOf (p.compressBelow->get()), "Bassi", false);
                g.setColour (Palette::accentLight.withAlpha (0.8f));
                g.fillRect (Rectangle<float> (xe - 0.75f, r.getY(), 1.5f, r.getHeight()));
                bandName (g, r, xe + 7.0f, "Armoniche", Justification::centredLeft, 1);
            };
            resized();
        }
        void refresh() override
        {
            rows[1]->setEnabled (p.compOn->get()); rows[2]->setEnabled (p.compOn->get());
            rows[3]->setEnabled (p.enhOn->get());  rows[4]->setEnabled (p.enhOn->get());
        }
        void resized() override
        {
            beginPanels();
            auto r = content();
            showGraph (r.removeFromLeft (510));
            r.removeFromLeft (gap);
            // ogni riquadro ha il suo interruttore in alto a sinistra; il compressore e' quello principale
            auto head = [this] (Rectangle<int> box, Button* b)
            {
                auto in = panel (box, {}, b == toggles[0] ? Weight::primary : Weight::side);
                b->setBounds (in.withTop (box.getY() + 8).withHeight (32).withX (in.getX() - 3));
                return in.withTop (box.getY() + 44);
            };
            const int kh = cellH (104);
            auto a = head (r.removeFromTop (44 + kh + 10 + meterH + 12), toggles[0]);
            fillRow ({ rows[0], rows[1], rows[2] }, a.removeFromTop (kh));
            meter = a.removeFromBottom (meterH);
            r.removeFromTop (gap);
            const int cw = (r.getWidth() - gap - 4 * pad) / 3;
            fillRow ({ rows[3], rows[4] }, head (r.removeFromLeft (2 * cw + 2 * pad), toggles[1]).removeFromBottom (kh));
            r.removeFromLeft (gap);
            fillRow ({ rows[5] }, head (r, toggles[2]).removeFromBottom (kh));
        }
        void paintExtra (Graphics& g) override
        {
            paintPanels (g);
            // riduzione del compressore dei bassi (0..-18 dB)
            const float gr = jlimit (0.0f, 18.0f, -p.meterA.load());
            paintMeter (g, meter, "Riduzione bassi", dbText (-gr), 0.0f, glide (barOf (meter), gr / 18.0f));
        }
        void repaintChanged() override
        {
            const float v = std::round (p.meterA.load() * 10.0f);
            if (v != last) { last = v; repaint (meterArea (meter)); }
        }
    private:
        LowControl& p;
        std::vector<Slider*> rows;
        std::vector<Button*> toggles;
        Rectangle<int> meter;
        float last = std::numeric_limits<float>::quiet_NaN();
    };
    inline AudioProcessorEditor* LowControl::createEditor()          { return new LowControlEditor (*this); }


    inline AudioProcessorEditor* DynamicBand::createEditor()         { return new DynamicBandEditor (*this); }
    inline AudioProcessorEditor* VoiceDeepener::createEditor()       { return new VoiceDeepenerEditor (*this); }
    inline AudioProcessorEditor* StereoWider::createEditor()         { return new WiderEditor (*this); }
    inline AudioProcessorEditor* MultibandCompressor::createEditor() { return new MultibandEditor (*this); }
    inline AudioProcessorEditor* DeEsser::createEditor()             { return new DeEsserEditor (*this); }
    inline AudioProcessorEditor* NoiseReduction::createEditor()      { return new NoiseReductionEditor (*this); }
}
