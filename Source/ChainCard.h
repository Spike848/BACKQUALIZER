#pragma once
// Riquadro di un effetto nella catena in basso. Il disegno viene sempre dai dati veri dell'effetto: curva calcolata dai
// parametri, riduzione e nota lette dai suoi misuratori (atomici, scritti dal thread audio). Per i plugin esterni non
// c'e' un dato economico da leggere: icona neutra, produttore e formato, mai una curva inventata.

class FxCard : public juce::Component, public juce::SettableTooltipClient
{
public:
    juce::String name;
    bool bypassed = false, crashed = false;
    std::function<void()> onOpen, onPower, onMenu;

    FxCard() { setRepaintsOnMouseActivity (false); }

    juce::Rectangle<float> powerRect() const { return { (float) getWidth() - 33.0f, 6.0f, 26.0f, 26.0f }; }

    void mouseUp (const juce::MouseEvent& e) override
    {
        repaint();
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
        if (! e.mouseWasClicked()) return;
        if (powerRect().contains (e.position)) { if (onPower) onPower(); }
        else if (onOpen) onOpen();
    }
    void mouseDown (const juce::MouseEvent&) override  { repaint(); }
    void mouseEnter (const juce::MouseEvent& e) override { overPower = powerRect().contains (e.position); repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { overPower = false; repaint(); }
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (const bool p = powerRect().contains (e.position); p != overPower) { overPower = p; repaint(); }
    }
    void resized() override { layout(); staticDirty = true; }

    /** Sceglie il tipo di disegno (una volta, quando il riquadro nasce). */
    void attach (PluginSlot& s)
    {
        fx = dynamic_cast<AuditionFx::EffectBase*> (s.instance.get());
        view = View::plugin;
        if (fx != nullptr)
        {
            using K = AuditionFx::Kind;
            fxKind = fx->info.kind;
            switch (fxKind)
            {
                case K::parametricEQ: case K::apoEQ:                                      view = View::curve; break;
                case K::multiband: case K::dynamicBand: case K::voiceClean: case K::tonalBalance: case K::dereverb:
                case K::voiceRestore: case K::autoVocoder: case K::glitch:                view = View::curve; live = true; break;
                case K::deesser:                                                          view = View::curveMeter; live = true; break;
                case K::compressor: case K::hardLimiter: case K::dynamics: case K::lowControl: view = View::transfer; break;
                case K::pitchCorrector:                                                   view = View::pitch; break;
                case K::retroColor:                                                       view = View::modules; live = true; break;
                default:                                                                  view = View::meter; break;
            }
        }
        layout();
        update (s, false, 0);
    }

    /** Un giro del timer (60 al secondo). running: l'effetto sta lavorando davvero (altrimenti i misuratori sono fermi
        all'ultimo valore e si mostrano a riposo). Si ridisegna solo la parte cambiata. */
    void update (PluginSlot& s, bool running, int tick)
    {
        running = running && ! bypassed && ! crashed;
        if (tick % 30 == 0) updateInfo (s, running);
        if (fx == nullptr) return;
        if (tick % 8 == 0) updateParameters();
        const bool first = tick == 0;
        if (hasBar())
        {
            const float t = running ? barTarget() : barRest();
            const float before = bar;
            bar = first ? t : bar + (t - bar) * (std::abs (t) > std::abs (bar) ? 0.45f : 0.14f);
            if (std::abs (t - bar) < 0.0005f) bar = t;
            if (std::abs (bar - shownBar) * barArea.getWidth() > 0.3f || (bar != before && bar == t)) { shownBar = bar; repaint (barArea.expanded (3.0f).getSmallestIntegerContainer()); }
            if (tick % 6 == 0)
                if (const auto v = valueText (running); v != value) { value = v; repaint (textArea.expanded (2.0f).getSmallestIntegerContainer()); }
        }
        if (view == View::pitch && tick % 3 == 0)
            if (const auto n = running && fx->meterA.load() >= 0.0f ? AuditionFx::PitchCorrector::noteName (fx->meterA.load()) : juce::String ("--"); n != note)
            { note = n; repaint (plot.toNearestInt().expanded (2)); }
        if (live && tick % 2 == 0 && updateLive (running)) repaint (plot.expanded (4.0f).getSmallestIntegerContainer());
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        const auto r = getLocalBounds().toFloat();
        const bool hot = isMouseOver (true), down = hot && isMouseButtonDown() && ! overPower;
        const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int W = jmax (1, roundToInt (r.getWidth() * px)), H = jmax (1, roundToInt (r.getHeight() * px));
        if (staticDirty || cacheLost (layer) || px != staticScale || layer.getWidth() != W || layer.getHeight() != H) renderStatic (px, W, H);
        g.setOpacity (1.0f);
        if (px == 1.0f) g.drawImageAt (layer, 0, 0);
        else g.drawImageTransformed (layer, AffineTransform::scale (1.0f / px));
        if (hot)
        {
            g.setColour (Colours::white.withAlpha (down ? 0.0f : 0.035f));
            g.fillRoundedRectangle (r, corner);
            g.setColour (Palette::fireOrange.withAlpha (down ? 1.0f : 0.75f));
            g.drawRoundedRectangle (r.reduced (0.5f), corner, down ? 1.6f : 1.0f);
        }
        // accensione
        if (const auto pr = powerRect(); g.clipRegionIntersects (pr.getSmallestIntegerContainer()))
        {
            const bool ph = hot && overPower, pd = ph && isMouseButtonDown();
            g.setColour (pd ? Palette::fireOrange.withAlpha (0.30f) : Colours::white.withAlpha (ph ? 0.14f : 0.05f));
            g.fillEllipse (pr);
            Ui::drawIcon (g, "power", pr.reduced (6.0f), off() ? (ph ? Palette::text : Palette::textDim) : (ph ? Palette::fireYellow : Palette::fireOrange));
        }
        if (live && ! curve.empty() && g.clipRegionIntersects (plot.getSmallestIntegerContainer())) drawLive (g);
        if (view == View::pitch) drawNote (g);
        if (hasBar()) drawBar (g);
    }

private:
    enum class View { plugin, curve, curveMeter, transfer, meter, pitch, modules };
    static constexpr int N = 97;            // punti delle curve, 20 Hz .. 20 kHz
    static constexpr float corner = 8.0f;    // meno del pannello che li contiene
    using Curve = std::vector<float>;       // 0 = fondo, 1 = cima del disegno

    AuditionFx::EffectBase* fx = nullptr;   // valido finche' vive il riquadro (ChainStrip::refresh lo rifa' quando cambia la catena)
    View view = View::plugin;
    AuditionFx::Kind fxKind = AuditionFx::Kind::parametricEQ;
    bool live = false, overPower = false, staticDirty = true;
    Curve curve, base;                      // curva principale e curva attenuata di riferimento
    float zero = -1.0f;                     // linea dello zero (0..1), < 0 = niente
    float bar = 0.0f, shownBar = -10.0f;
    juce::String label, value, footer, cpuText, latText, note { "--" }, maker;
    juce::Colour cpuColour { Palette::textDim };
    juce::uint32 paramHash = 0;
    int apoAge = 0;
    std::shared_ptr<AuditionFx::ApoProgram> apoProgram;
    juce::Image layer;
    float staticScale = 0.0f;
    juce::Rectangle<float> body, plot, textArea, barArea, footArea;

    bool off() const { return bypassed || crashed; }
    bool hasBar() const { return view == View::transfer || view == View::meter || view == View::pitch || view == View::curveMeter; }
    template <class T> T& as() const { return static_cast<T&> (*fx); }
    AuditionFx::Kind kind() const { return fxKind; }   // copia: il disegno non tocca mai l'effetto (potrebbe essere gia' stato tolto)
    static float hzAt (int i) { return 20.0f * std::pow (1000.0f, (float) i / (float) (N - 1)); }
    static juce::String dbText (float v, int decimals = 1)
    {
        if (std::abs (v) < 0.05f) v = 0.0f;
        return (v > 0.0f ? "+" : "") + juce::String (v, decimals) + " dB";
    }

    void layout()
    {
        const auto r = getLocalBounds().toFloat();
        footArea = r.reduced (13.0f, 0.0f).withTop (r.getBottom() - 25.0f).withHeight (16.0f);
        body = r.reduced (13.0f, 0.0f).withTop (37.0f).withBottom (footArea.getY() - 5.0f);
        plot = body;
        textArea = barArea = {};
        if (view == View::transfer || view == View::curveMeter)
        {
            auto side = body;
            plot = side.removeFromLeft (std::floor (body.getWidth() * 0.52f));
            side.removeFromLeft (14.0f);
            placeBar (side);
        }
        else if (view == View::pitch)
        {
            auto side = body;
            plot = side.removeFromLeft (58.0f);
            side.removeFromLeft (10.0f);
            placeBar (side);
        }
        else if (view == View::meter) placeBar (body);
        if (view == View::curve || view == View::transfer || view == View::curveMeter) plot = plot.reduced (4.0f, 3.0f);   // il riquadro scuro resta sui margini
    }
    void placeBar (juce::Rectangle<float> a)
    {
        auto c = a.withSizeKeepingCentre (a.getWidth(), 29.0f);
        textArea = c.removeFromTop (18.0f);
        barArea = c.removeFromBottom (6.0f);
    }

    // ------------------------------------------------------------------ dati
    void updateInfo (PluginSlot& s, bool running)
    {
        juce::String c, l;
        juce::Colour cc = Palette::textDim;
        if (s.instance != nullptr && ! crashed)
        {
            const double sr = s.instance->getSampleRate() > 0.0 ? s.instance->getSampleRate() : 48000.0;
            const double ms = s.instance->getLatencySamples() * 1000.0 / sr;
            l = juce::String (ms, ms >= 99.95 || ms == 0.0 ? 0 : 1) + " ms";
            const float load = running ? s.cpuLoad.load() * 100.0f : 0.0f;
            c = "CPU " + juce::String (load, 1) + "%";
            cc = load >= 50.0f ? Palette::mute : (load >= 25.0f ? Palette::warning : Palette::textDim);
        }
        if (fx == nullptr)
        {
            maker = s.description.manufacturerName;
            footer = crashed ? "Escluso per un errore" : (off() ? "Spento" : s.description.pluginFormatName);
        }
        if (c != cpuText || l != latText || cc != cpuColour) { cpuText = c; latText = l; cpuColour = cc; restyle(); }
    }
    void restyle() { staticDirty = true; repaint(); }

    /** Parametri cambiati: si rifanno la curva e le scritte. Il confronto costa una somma dei valori. */
    void updateParameters()
    {
        juce::uint32 h = 2166136261u;
        for (auto* p : fx->getParameters()) { const float v = p->getValue(); juce::uint32 u; std::memcpy (&u, &v, sizeof (u)); h = (h ^ u) * 16777619u; }
        bool changed = h != paramHash || curve.empty();
        if (kind() == AuditionFx::Kind::apoEQ && ++apoAge % 8 == 1)   // la configurazione non e' un parametro: si guarda una volta al secondo
            if (auto prog = as<AuditionFx::ApoEQ>().getProgram(); prog != apoProgram) { apoProgram = prog; changed = true; }
        if (! changed) return;
        paramHash = h;
        rebuild();
        restyle();
    }

    /** Risposta in frequenza dei filtri f (dB) nei punti della curva. */
    static void response (const std::vector<AuditionFx::Biquad>& f, double sr, std::vector<double>& out)
    {
        out.assign ((size_t) N, 0.0);
        for (int i = 0; i < N; ++i)
        {
            const double w = juce::MathConstants<double>::twoPi * juce::jmin ((double) hzAt (i), sr * 0.499) / sr;
            const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
            std::complex<double> h (1.0, 0.0);
            for (auto& q : f) h *= q.response (z1, z2);
            out[(size_t) i] = 20.0 * std::log10 (juce::jmax (1.0e-6, std::abs (h)));
        }
    }
    double rate() const { return fx->getSampleRate() > 0.0 ? fx->getSampleRate() : 48000.0; }

    /** Curva di un equalizzatore: scala simmetrica che si allarga (12, 18, 24.. dB) quanto serve. */
    void setEqCurve (const std::vector<double>& d)
    {
        double pk = 0.0;
        for (double v : d) pk = juce::jmax (pk, v);   // la scala segue le esaltazioni; i tagli profondi escono dal fondo
        double cut = 0.0;
        for (double v : d) cut = juce::jmin (cut, v);
        const double range = juce::jlimit (12.0, 48.0, std::ceil ((juce::jmax (pk, juce::jmin (-cut, 24.0)) + 2.0) / 6.0) * 6.0);
        curve.resize ((size_t) N);
        for (int i = 0; i < N; ++i) curve[(size_t) i] = (float) juce::jlimit (0.0, 1.0, 0.5 + 0.5 * d[(size_t) i] / range);
        zero = 0.5f;
    }

    /** Curva ingresso -> uscita da -60 a 0 dB. */
    template <class F> void setTransfer (F&& outOf)
    {
        curve.resize ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const double in = -60.0 + 60.0 * i / (N - 1);
            curve[(size_t) i] = (float) juce::jlimit (0.0, 1.0, (outOf (in) + 60.0) / 60.0);
        }
    }

    void rebuild()
    {
        using namespace AuditionFx;
        std::vector<double> d;
        auto firstPart = [] (const juce::String& s) { return s.upToFirstOccurrenceOf (" (", false, false); };
        label = "Riduzione";
        switch (kind())
        {
            case Kind::parametricEQ:
            {
                auto& p = as<ParametricEQ>();
                const auto filters = p.design (rate());
                response (filters, rate(), d);
                for (auto& v : d) v += p.masterGain->get();
                setEqCurve (d);
                int n = (p.hpOn->get() ? 1 : 0) + (p.lpOn->get() ? 1 : 0) + (p.lsOn->get() && p.lsGain->get() != 0.0f ? 1 : 0) + (p.hsOn->get() && p.hsGain->get() != 0.0f ? 1 : 0);
                for (int b = 0; b < ParametricEQ::numBands; ++b) n += p.bOn[b]->get() && p.bGain[b]->get() != 0.0f ? 1 : 0;
                footer = n == 0 ? juce::String (p.masterGain->get() == 0.0f ? "Piatto" : "Solo guadagno") : juce::String (n) + (n == 1 ? " banda attiva" : " bande attive");
                break;
            }
            case Kind::apoEQ:
            {
                auto& p = as<ApoEQ>();
                d.assign ((size_t) N, 0.0);
                int n = 0;
                bool graphic = false;
                if (apoProgram != nullptr)
                {
                    const double sr = apoProgram->sampleRate > 0.0 ? apoProgram->sampleRate : 48000.0;
                    response (apoProgram->ch[0].filters, sr, d);
                    for (int i = 0; i < N; ++i) d[(size_t) i] += apoProgram->graphicDb (0, hzAt (i)) + apoProgram->ch[0].gainDb + p.outGain->get();
                    n = (int) apoProgram->ch[0].filters.size();
                    graphic = ! apoProgram->ch[0].graphic.empty();
                }
                setEqCurve (d);
                footer = n == 0 && ! graphic ? juce::String ("Piatto") : (n > 0 ? juce::String (n) + (n == 1 ? " filtro" : " filtri") : juce::String()) + (graphic ? (n > 0 ? " + GraphicEQ" : "GraphicEQ") : "");
                break;
            }
            case Kind::compressor:
            {
                auto& p = as<Compressor>();
                const double thr = p.threshold->get(), slope = 1.0 / juce::jmax (1.0f, p.ratio->get()) - 1.0, mk = p.outGain->get();
                setTransfer ([=] (double in) { return in + juce::jmax (0.0, in - thr) * slope + mk; });
                footer = juce::String (thr, 1) + " dB   " + juce::String (p.ratio->get(), 1) + ":1";
                break;
            }
            case Kind::hardLimiter:
            {
                auto& p = as<HardLimiter>();
                const double ceil = p.ceiling->get(), boost = p.boost->get();
                setTransfer ([=] (double in) { return juce::jmin (in + boost, ceil); });
                footer = "Tetto " + juce::String (ceil, 1) + " dB" + (boost != 0.0 ? "   In " + dbText ((float) boost) : juce::String());
                break;
            }
            case Kind::dynamics:
            {
                auto& p = as<Dynamics>();
                const bool gate = p.gateOn->get(), comp = p.compOn->get(), exp = p.expOn->get(), lim = p.limOn->get();
                const double gT = p.gateThr->get(), eT = p.expThr->get(), eR = p.expRatio->get(), cT = p.compThr->get(),
                             cS = 1.0 / juce::jmax (1.0f, p.compRatio->get()) - 1.0, mk = p.compMakeup->get(), lT = p.limThr->get();
                setTransfer ([=] (double in)
                {
                    double o = in;
                    if (gate && in < gT) return -200.0;
                    if (exp && in < eT) o += juce::jmax (-96.0, (in - eT) * (eR - 1.0));
                    if (comp) o += juce::jmax (0.0, in - cT) * cS + mk;
                    return lim ? juce::jmin (o, lT) : o;
                });
                juce::StringArray on;
                if (gate) on.add ("gate"); if (exp) on.add ("espansore"); if (comp) on.add ("compressore"); if (lim) on.add ("limitatore");
                footer = on.isEmpty() ? juce::String ("Nessun modulo acceso") : on.size() == 1 ? on[0].substring (0, 1).toUpperCase() + on[0].substring (1) : juce::String (on.size()) + " moduli su 4";
                break;
            }
            case Kind::lowControl:
            {
                auto& p = as<LowControl>();
                const double thr = p.threshold->get(), lg = p.lowGain->get(), og = p.outGain->get();
                const bool on = p.compOn->get();
                setTransfer ([=] (double in) { return (on ? in - juce::jmax (0.0, in - thr) * 0.75 + lg : in) + og; });   // rapporto fisso 4:1
                footer = "Sotto " + juce::String (juce::roundToInt (p.compressBelow->get())) + " Hz";
                break;
            }
            case Kind::deesser:
            {
                auto& p = as<DeEsser>();
                footer = p.mode->getIndex() == 0 ? hzText (p.freq->get()) + " a " + hzText (p.freqHi->get()) : juce::String ("Tutto il segnale");
                break;
            }
            case Kind::multiband:
            {
                auto& p = as<MultibandCompressor>();
                footer = "Incroci " + hzText (p.xLow->get()) + " e " + hzText (p.xHigh->get());
                const float t[] = { p.band[0].bypass->get() ? 0.0f : p.band[0].gain->get(), p.band[1].bypass->get() ? 0.0f : p.band[1].gain->get(), p.band[2].bypass->get() ? 0.0f : p.band[2].gain->get() };
                bandsShape (p, t, base);
                break;
            }
            case Kind::dynamicBand:
            {
                auto& p = as<DynamicBand>();
                footer = hzText (p.lowF->get()) + " a " + hzText (p.highF->get());
                // riferimento: la forma alla riduzione massima (range)
                bandShape (p, p.range->get(), base, juce::jmax (6.0f, p.range->get()) + 1.0f);
                break;
            }
            case Kind::voiceClean:   footer = "Riduzione " + juce::String (juce::roundToInt (as<VoiceClean>().amount->get())) + "%"; break;
            case Kind::dereverb:     footer = juce::String (u8"Quantit\u00e0 ") + juce::String (juce::roundToInt (as<VoiceDereverb>().amount->get())) + "%"; break;
            case Kind::tonalBalance: footer = juce::String (u8"Intensit\u00e0 ") + juce::String (as<TonalBalance>().amount->get(), 1); break;
            case Kind::glitch:       footer = as<Glitch>().scene->getCurrentChoiceName() + ", quanto " + juce::String (juce::roundToInt (as<Glitch>().amount->get())) + "%"; break;
            case Kind::voiceRestore: footer = "Mix " + juce::String (juce::roundToInt (as<VoiceRestore>().mix->get())) + "%"; break;
            case Kind::autoVocoder:  footer = firstPart (as<AutoVocoder>().harmony->getCurrentChoiceName()) + ", mix " + juce::String (juce::roundToInt (as<AutoVocoder>().mix->get())) + "%"; break;
            case Kind::pitchCorrector:
            {
                auto& p = as<PitchCorrector>();
                label = "Correzione";
                footer = firstPart (p.key->getCurrentChoiceName()) + " " + firstPart (p.scale->getCurrentChoiceName());
                break;
            }
            case Kind::denoise:      footer = firstPart (as<NoiseReduction>().mode->getCurrentChoiceName()); break;
            case Kind::deepener:
                label = juce::String (u8"Intensit\u00e0 ") + juce::String (juce::roundToInt (as<VoiceDeepener>().amount->get())) + "%";
                footer = firstPart (as<VoiceDeepener>().mode->getCurrentChoiceName());
                break;
            case Kind::wider:
                label = "Larghezza";
                footer = as<StereoWider>().bassMono->get() ? "Mono sotto " + hzText (as<StereoWider>().bassFreq->get()) : juce::String ("Bassi in stereo");
                break;
            case Kind::retroColor:
            {
                // i due moduli piu' presenti
                const auto a = retroAmounts();
                int i1 = -1, i2 = -1;
                for (int k = 0; k < 7; ++k)
                    if (a[(size_t) k] > 0.005f)
                    {
                        if (i1 < 0 || a[(size_t) k] > a[(size_t) i1]) { i2 = i1; i1 = k; }
                        else if (i2 < 0 || a[(size_t) k] > a[(size_t) i2]) i2 = k;
                    }
                static const char* names[] = { "Rumore", "Oscill.", "Distors.", "Digitale", "Spazio", "Perdita", "Eco" };
                footer = i1 < 0 ? juce::String ("Moduli a zero") : juce::String (names[i1]) + (i2 >= 0 ? ", " + juce::String (names[i2]) : juce::String());
                break;
            }
            default: footer = {}; break;
        }
        if (off()) footer = crashed ? "Escluso per un errore" : "Spento";
        value = valueText (false);
        if (live) updateLive (false);
        if (curve.empty()) curve.assign ((size_t) N, 0.0f);
    }

    static juce::String hzText (float hz) { return hz >= 1000.0f ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz"; }

    std::array<float, 7> retroAmounts() const
    {
        auto& p = as<AuditionFx::RetroColor>();
        const float m = p.magnitude->get() / 100.0f;
        std::array<float, 7> a { p.noiseAmt->get(), p.wobbleAmt->get(), p.distortAmt->get(), p.digitalAmt->get(), p.spaceAmt->get(), p.lossAmt->get(), p.echoAmt->get() };
        for (auto& v : a) v = juce::jlimit (0.0f, 1.0f, v * m / 100.0f);
        return a;
    }

    void bandShape (AuditionFx::DynamicBand& p, double grDb, Curve& out, float range)
    {
        const double sr = rate(), lo = juce::jlimit (10.0, sr * 0.45, (double) p.lowF->get()), hi = juce::jlimit (lo * 1.01, sr * 0.45, juce::jmax (lo * 1.01, (double) p.highF->get()));
        AuditionFx::Biquad a, b;
        AuditionFx::DynamicBand::sectionsFor (sr, lo, hi, grDb, a, b);
        std::vector<double> d;
        response ({ a, b, a, b }, sr, d);   // le due sezioni si applicano due volte, come nell'effetto
        out.resize ((size_t) N);
        for (int i = 0; i < N; ++i) out[(size_t) i] = cutPos ((float) d[(size_t) i], range);
    }
    /** Guadagno t (dB) delle tre bande del multibanda, morbido agli incroci (come nella sua finestra). */
    static void bandsShape (AuditionFx::MultibandCompressor& p, const float* t, Curve& out)
    {
        const float x1 = p.xLow->get(), x2 = p.xHigh->get(), og = p.outGain->get();
        out.resize ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const float f = hzAt (i), a = f / x1, b = x2 / f;
            const float w0 = 1.0f / (1.0f + a * a * a * a), w2 = 1.0f / (1.0f + b * b * b * b), w1 = juce::jmax (0.0f, 1.0f - w0 - w2);
            out[(size_t) i] = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * (w0 * t[0] + w1 * t[1] + w2 * t[2] + og) / 18.0f);
        }
    }
    /** Posizione di un taglio (dB <= 0) con lo zero vicino alla cima. */
    static float cutPos (float db, float range) { return juce::jlimit (0.0f, 1.0f, 0.86f + 0.86f * db / range); }

    /** Curve che si muovono con l'audio; true se qualcosa e' cambiato in modo visibile. */
    bool updateLive (bool running)
    {
        using namespace AuditionFx;
        next.assign ((size_t) N, 0.0f);
        switch (kind())
        {
            case Kind::multiband:
            {
                auto& p = as<MultibandCompressor>();
                const float gr[] = { fx->meterA.load(), fx->meterB.load(), fx->meterC.load() };
                float t[3];
                for (int k = 0; k < 3; ++k) t[k] = p.band[k].bypass->get() ? 0.0f : p.band[k].gain->get() + (running ? gr[k] : 0.0f);
                bandsShape (p, t, next);
                zero = 0.5f;
                break;
            }
            case Kind::dynamicBand:
            {
                auto& p = as<DynamicBand>();
                bandShape (p, running ? std::abs (fx->meterA.load()) : 0.0, next, juce::jmax (6.0f, p.range->get()) + 1.0f);
                zero = cutPos (0.0f, 1.0f);
                break;
            }
            case Kind::deesser:
            {
                // la banda delle "s" (o tutto) scende della riduzione in corso; tratto attenuato: riduzione massima impostata
                auto& p = as<DeEsser>();
                const bool band = p.mode->getIndex() == 0;
                const float mx = juce::jmax (1.0f, p.range->get()), gr = running ? fx->meterA.load() : 0.0f, f1 = p.freq->get(), f2 = juce::jmax (f1 * 1.05f, p.freqHi->get());
                base.resize ((size_t) N);
                for (int i = 0; i < N; ++i)
                {
                    const float f = hzAt (i), a = f1 / f, b = f / f2;
                    const float w = band ? 1.0f / ((1.0f + std::pow (a, 12.0f)) * (1.0f + std::pow (b, 12.0f))) : 1.0f;
                    next[(size_t) i] = cutPos (gr * w, mx + 2.0f);
                    base[(size_t) i] = cutPos (-mx * w, mx + 2.0f);
                }
                zero = cutPos (0.0f, 1.0f);
                break;
            }
            case Kind::voiceClean:
            {
                auto& p = as<VoiceClean>();
                double v[VoiceClean::numBands];
                for (int k = 0; k < VoiceClean::numBands; ++k) v[k] = running ? std::pow (10.0, (double) p.bandDb[k].load (std::memory_order_relaxed) / 20.0) : 1.0;
                const double amt = juce::jlimit (0.0, 1.0, (double) p.amount->get() / 100.0);
                for (int i = 0; i < N; i += 2) next[(size_t) i] = cutPos ((float) juce::jmin (0.0, VoiceClean::responseDb (hzAt (i), v, amt)), 36.0f);
                for (int i = 1; i < N; i += 2) next[(size_t) i] = 0.5f * (next[(size_t) i - 1] + next[(size_t) i + 1]);
                zero = cutPos (0.0f, 1.0f);
                break;
            }
            case Kind::dereverb:
            {
                auto& p = as<VoiceDereverb>(); const auto& f = VoiceDereverb::bandHz(); int k = 0;
                for (int i = 0; i < N; ++i)
                {
                    const float hz = hzAt (i); while (k < VoiceNet::bands - 2 && f[(size_t) k + 1] < hz) ++k;
                    float s = 0.0f; int m = 0; for (int j = juce::jmax (0, k - 4); j <= juce::jmin (VoiceNet::bands - 1, k + 4); ++j, ++m) s += p.shown[(size_t) j].load (std::memory_order_relaxed);
                    next[(size_t) i] = cutPos (running ? 20.0f * std::log10 (juce::jlimit (0.001f, 1.0f, s / (float) m)) : 0.0f, 36.0f);
                }
                zero = cutPos (0.0f, 1.0f);
                break;
            }
            case Kind::tonalBalance:
            {
                auto& eng = as<TonalBalance>().engine;
                for (int i = 0; i < N; ++i)
                {
                    const float pos = (float) (std::log (hzAt (i) / 20.0) / std::log (1100.0)) * (float) (TonalBalanceDsp::numBands - 1);
                    const int k = juce::jlimit (0, TonalBalanceDsp::numBands - 2, (int) pos);
                    const float a = eng.curve[0][(size_t) k].load (std::memory_order_relaxed), b = eng.curve[0][(size_t) k + 1].load (std::memory_order_relaxed);
                    next[(size_t) i] = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * (running ? a + (b - a) * (pos - (float) k) : 0.0f) / 12.0f);
                }
                zero = 0.5f;
                break;
            }
            case Kind::glitch:
            {
                // attenuato: i blocchi dello schema; in primo piano: la voce che esce, lungo il giro
                auto& p = as<Glitch>();
                nextBase.assign ((size_t) N, 0.0f);
                const int sc = p.scene->getIndex();
                const auto bank = p.copyBank();
                const auto& s = bank.s[sc];
                for (int i = 0; i < N; ++i)
                {
                    const float at = (float) i / (float) N, step = at * (float) s.steps();
                    for (int b = 0; b < s.count; ++b)
                        if (const auto& q = s.b[b]; step >= (float) q.start && step < (float) q.end())
                            nextBase[(size_t) i] = juce::jmax (nextBase[(size_t) i], 0.9f * GlitchArt::shape (q, (step - (float) q.start) / (float) q.len, (float) q.len / (float) s.divs, p.tempo->get()));
                    if (running) next[(size_t) i] = 0.95f * std::pow (juce::jlimit (0.0f, 1.0f, p.engine.waveOut[(size_t) (at * (float) GlitchDsp::Engine::columns)].load (std::memory_order_relaxed)), 0.55f);
                }
                std::swap (base, nextBase);
                break;
            }
            case Kind::voiceRestore:
            {
                // spettro per bande: ingresso attenuato, restaurato in primo piano (da -90 a 0 dB)
                auto& p = as<VoiceRestore>();
                nextBase.assign ((size_t) N, 0.0f);
                if (running)
                    for (int i = 0; i < N; ++i)
                    {
                        const float hz = hzAt (i);
                        int k = 0;
                        while (k < VoiceRestore::numBands - 2 && VoiceRestore::bandHz[k + 1] < hz) ++k;
                        const float t = juce::jlimit (0.0f, 1.0f, std::log (hz / VoiceRestore::bandHz[k]) / std::log (VoiceRestore::bandHz[k + 1] / VoiceRestore::bandHz[k]));
                        auto at = [&] (const std::array<std::atomic<float>, VoiceRestore::numBands>& s)
                        { const float a = s[(size_t) k].load (std::memory_order_relaxed), b = s[(size_t) k + 1].load (std::memory_order_relaxed); return juce::jlimit (0.0f, 1.0f, (a + (b - a) * t + 90.0f) / 90.0f); };
                        next[(size_t) i] = at (p.specOut);
                        nextBase[(size_t) i] = at (p.specIn);
                    }
                std::swap (base, nextBase);
                break;
            }
            case Kind::autoVocoder:
            {
                // inviluppo delle bande che stanno suonando
                auto& p = as<AutoVocoder>();
                const int nb = juce::jlimit (2, AutoVocoder::maxBands, p.activeBands.load());
                if (running)
                    for (int i = 0; i < N; ++i)
                    {
                        const float pos = (float) i / (float) (N - 1) * (float) (nb - 1);
                        const int k = juce::jmin (nb - 2, (int) pos);
                        const float t = pos - (float) k, s = t * t * (3.0f - 2.0f * t);
                        auto lv = [&] (int j) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (p.bandLevels[(size_t) j].load (std::memory_order_relaxed), -90.0f) + 72.0f) / 72.0f); };
                        next[(size_t) i] = lv (k) + (lv (k + 1) - lv (k)) * s;
                    }
                break;
            }
            case Kind::retroColor:
            {
                const auto a = retroAmounts();
                next.assign (14, 0.0f);
                for (int k = 0; k < 7; ++k) { next[(size_t) k] = a[(size_t) k]; next[(size_t) (7 + k)] = running ? juce::jlimit (0.0f, 1.0f, as<RetroColor>().moduleLevel (k)) : 0.0f; }
                break;
            }
            default: return false;
        }
        if (curve.size() != next.size()) { curve = next; return true; }
        float mx = 0.0f;
        for (size_t i = 0; i < next.size(); ++i)
        {
            const float d = (next[i] - curve[i]) * 0.4f;   // movimento morbido
            curve[i] += d;
            mx = juce::jmax (mx, std::abs (d));
        }
        return mx * plot.getHeight() > 0.08f;
    }
    Curve next, nextBase;

    /** Barra: 0..1 (riduzione, quantita') oppure -1..1 (correzione dell'intonazione). */
    float barTarget() const
    {
        using namespace AuditionFx;
        switch (kind())
        {
            case Kind::dynamics:       return juce::jlimit (0.0f, 1.0f, -(fx->meterB.load() + fx->meterC.load()) / 24.0f);
            case Kind::denoise:        return juce::jlimit (0.0f, 1.0f, -fx->meterA.load() / 40.0f);
            case Kind::pitchCorrector: return fx->meterC.load() >= 0.0f ? juce::jlimit (-1.0f, 1.0f, fx->meterB.load() / 100.0f) : 0.0f;
            case Kind::deepener: case Kind::wider: return barRest();
            default:                   return juce::jlimit (0.0f, 1.0f, -fx->meterA.load() / 24.0f);
        }
    }
    float barRest() const
    {
        if (kind() == AuditionFx::Kind::deepener) return as<AuditionFx::VoiceDeepener>().amount->get() / 100.0f;
        if (kind() == AuditionFx::Kind::wider)    return as<AuditionFx::StereoWider>().width->get() / 200.0f;
        return 0.0f;
    }
    juce::String valueText (bool running) const
    {
        using namespace AuditionFx;
        switch (kind())
        {
            case Kind::pitchCorrector:
            {
                const int c = running && fx->meterC.load() >= 0.0f ? juce::roundToInt (fx->meterB.load()) : 0;
                return (c > 0 ? "+" : "") + juce::String (c) + " cent";
            }
            case Kind::deepener: return juce::String (-as<VoiceDeepener>().amount->get() * 0.01f, 2) + " semitoni";
            case Kind::wider:    return juce::String (juce::roundToInt (as<StereoWider>().width->get())) + "%";
            case Kind::dynamics: return dbText (running ? juce::jmax (-96.0f, fx->meterB.load() + fx->meterC.load()) : 0.0f);
            default:             return dbText (running ? fx->meterA.load() : 0.0f);
        }
    }

    // ------------------------------------------------------------------ disegno
    float alpha() const { return off() ? 0.32f : 1.0f; }
    // arancio = cio' che si e' impostato, viola = cio' che l'effetto sta misurando
    juce::Colour warm() const { return Palette::fireOrange.withMultipliedAlpha (alpha()); }
    juce::Colour warm2() const { return Palette::fireOrange.brighter (0.25f).withMultipliedAlpha (alpha()); }
    juce::Colour cool() const { return Palette::violet.brighter (0.35f).withMultipliedAlpha (alpha()); }
    juce::Colour cool2() const { return Palette::violet.brighter (0.7f).withMultipliedAlpha (alpha()); }

    juce::Path pathOf (const Curve& c) const
    {
        juce::Path p;
        const float dx = plot.getWidth() / (float) (c.size() - 1);
        for (size_t i = 0; i < c.size(); ++i)
        {
            const juce::Point<float> pt (plot.getX() + dx * (float) i, plot.getBottom() - plot.getHeight() * c[i]);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        return p;
    }
    void strokeCurve (juce::Graphics& g, const Curve& c, juce::Colour a, juce::Colour b) const
    {
        using namespace juce;
        const auto p = pathOf (c);
        const float y0 = plot.getBottom() - plot.getHeight() * jmax (0.0f, zero);
        {
            Path f (p);
            f.lineTo (plot.getRight(), y0); f.lineTo (plot.getX(), y0); f.closeSubPath();
            ColourGradient fg (a.withMultipliedAlpha (0.36f), 0.0f, plot.getY(), a.withMultipliedAlpha (zero >= 0.0f ? 0.22f : 0.03f), 0.0f, plot.getBottom(), false);
            if (zero > 0.0f && zero < 1.0f) fg.addColour (1.0 - zero, a.withMultipliedAlpha (0.06f));
            g.setGradientFill (fg);
            g.fillPath (f);
        }
        ColourGradient cg (a, plot.getX(), 0.0f, b, plot.getRight(), 0.0f, false);
        g.setGradientFill (cg);
        g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    void drawLive (juce::Graphics& g)
    {
        using namespace juce;
        if (view == View::modules)
        {
            // sette moduli: colonna continua = quantita' impostata, parte accesa = quanto lavora adesso
            const float cw = plot.getWidth() / 7.0f;
            for (int k = 0; k < 7; ++k)
            {
                const auto col = Rectangle<float> (plot.getX() + cw * (float) k, plot.getY(), cw, plot.getHeight()).withSizeKeepingCentre (9.0f, plot.getHeight());
                const float amt = curve[(size_t) k], lv = curve[(size_t) (7 + k)];
                g.setColour (Colours::white.withAlpha (0.05f));
                g.fillRoundedRectangle (col, 4.5f);
                if (amt < 0.004f) continue;
                const auto f = col.withTop (col.getBottom() - jmax (4.0f, col.getHeight() * amt));
                g.setColour (warm().withMultipliedAlpha (0.55f));
                g.fillRoundedRectangle (f, jmin (4.5f, f.getHeight() * 0.5f));
                if (lv > 0.01f)
                {
                    g.setColour (cool2());
                    g.fillRoundedRectangle (f.withTop (f.getBottom() - jmax (3.0f, f.getHeight() * lv)), 3.0f);
                }
            }
            return;
        }
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.expanded (1.0f).getSmallestIntegerContainer());
        if (kind() == AuditionFx::Kind::voiceRestore && base.size() == curve.size())
        {
            g.setColour (cool().withMultipliedAlpha (0.35f));
            auto p = pathOf (base);
            p.lineTo (plot.getRight(), plot.getBottom()); p.lineTo (plot.getX(), plot.getBottom()); p.closeSubPath();
            g.fillPath (p);
        }
        strokeCurve (g, curve, cool(), cool2());
    }
    void drawNote (juce::Graphics& g) const
    {
        const bool heard = note != "--";
        g.setColour (heard && ! off() ? Palette::text : Palette::textDim.withAlpha (0.6f));
        g.setFont (numberFont (25.0f, true));
        g.drawText (note, plot, juce::Justification::centred, false);
    }
    void drawBar (juce::Graphics& g) const
    {
        using namespace juce;
        if (g.clipRegionIntersects (textArea.getSmallestIntegerContainer()))
        {
            g.setColour (off() ? Palette::textDim.withAlpha (0.6f) : Palette::text);
            const float w = Ui::readout (nullptr, value, {}, 13.5f, true) + 1.0f;
            Ui::readout (&g, value, textArea.withLeft (textArea.getRight() - w).withWidth (w + 2.0f), 13.5f, true);
        }
        const float rad = barArea.getHeight() * 0.5f;
        const bool centred = view == View::pitch || kind() == AuditionFx::Kind::wider;
        auto f = barArea;
        if (view == View::pitch)
        {
            const float cx = barArea.getCentreX(), e = cx + bar * barArea.getWidth() * 0.5f;
            f = barArea.withLeft (jmin (cx, e) - 2.0f).withRight (jmax (cx, e) + 2.0f);
        }
        else if (centred) f = barArea.withSizeKeepingCentre (jmax (barArea.getHeight(), barArea.getWidth() * bar), barArea.getHeight());
        else f = barArea.withWidth (barArea.getWidth() * bar);
        if (f.getWidth() < 0.6f) return;
        const bool setting = kind() == AuditionFx::Kind::deepener || kind() == AuditionFx::Kind::wider;
        g.setGradientFill (ColourGradient (setting ? warm() : cool(), barArea.getX(), 0.0f, setting ? warm2() : cool2(), barArea.getRight(), 0.0f, false));
        if (! centred && f.getWidth() < barArea.getHeight())   // appena accennata: la punta resta tonda dentro la barra
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (f.getSmallestIntegerContainer());
            g.fillRoundedRectangle (barArea.withWidth (barArea.getHeight()), rad);
        }
        else g.fillRoundedRectangle (f, rad);
    }

    /** Tutto quello che non si muove: superficie, nome, griglia, curve ferme, scritte in basso. */
    void renderStatic (float px, int W, int H)
    {
        using namespace juce;
        staticDirty = false;
        staticScale = px;
        if (layer.getWidth() != W || layer.getHeight() != H) layer = cachedImage (Image::ARGB, W, H, true);
        else layer.clear (layer.getBounds());
        Graphics g (layer);
        g.addTransform (AffineTransform::scale (px));
        const auto r = getLocalBounds().toFloat();
        const float dim = off() ? 0.6f : 1.0f;
        g.setGradientFill (ColourGradient (Colour (0xff242121).withMultipliedAlpha (dim), 0.0f, 0.0f, Colour (0xff181516).withMultipliedAlpha (dim), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        Sangue::dried (g, r, 3.8f, corner, 0.95f * dim, 3.4f);   // nello strato fermo: non costa niente a ogni fotogramma

        // nome: acceso o spento lo dice gia' il pulsante a destra, niente altre spie
        const auto pr = powerRect();
        g.setColour (crashed ? Palette::mute : off() ? Palette::textDim : Palette::text);
        g.setFont (FontOptions (13.5f, Font::bold));
        g.drawText (name, Rectangle<float> (13.0f, pr.getY(), pr.getX() - 17.0f, pr.getHeight()), Justification::centredLeft, true);

        // piede: cosa e' impostato a sinistra, CPU e latenza a destra
        float x = footArea.getRight();
        auto right = [&] (const String& t, Colour c)
        {
            if (t.isEmpty()) return;
            const float w = Ui::readout (nullptr, t, {}, 11.5f) + 1.0f;
            x -= w;
            g.setColour (c.withMultipliedAlpha (dim));
            Ui::readout (&g, t, { x, footArea.getY(), w + 2.0f, footArea.getHeight() }, 11.5f);
            x -= 10.0f;
        };
        right (latText, Palette::textDim);
        right (cpuText, cpuColour);
        g.setColour (Palette::text.withAlpha (off() ? 0.5f : 0.78f));
        Ui::readout (&g, footer, footArea.withRight (x), 11.5f);

        if (view == View::plugin) { drawPlugin (g); return; }
        if (hasBar())
        {
            g.setColour (Palette::textDim.withMultipliedAlpha (dim));
            g.setFont (FontOptions (12.0f));
            Ui::readout (&g, label, textArea, 12.0f);
            g.setColour (Colour (0xff0d0b0b));
            g.fillRoundedRectangle (barArea, barArea.getHeight() * 0.5f);
            g.setColour (Ui::hairline (0.08f));
            g.drawRoundedRectangle (barArea, barArea.getHeight() * 0.5f, 1.0f);
        }
        if (view == View::pitch || view == View::modules || view == View::meter) return;

        // fondo del grafico, con la griglia appena accennata
        g.setColour (Colour (0xff0d0b0b).withAlpha (0.55f * dim));
        g.fillRoundedRectangle (plot.expanded (4.0f, 3.0f), 5.0f);
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.expanded (1.0f).getSmallestIntegerContainer());
        if (view == View::transfer)
        {
            g.setColour (Ui::hairline (0.16f * dim));   // diagonale: uscita uguale all'ingresso
            g.drawLine (plot.getX(), plot.getBottom(), plot.getRight(), plot.getY(), 1.0f);
        }
        else
        {
            g.setColour (Ui::hairline (0.06f * dim));
            for (float t : { 0.2330f, 0.5663f, 0.8997f }) g.fillRect (Rectangle<float> (std::round (plot.getX() + plot.getWidth() * t), plot.getY(), 1.0f, plot.getHeight()));   // 100 Hz, 1 kHz, 10 kHz
            if (zero >= 0.0f)
            {
                g.setColour (Ui::hairline (0.16f * dim));
                g.fillRect (Rectangle<float> (plot.getX(), std::round (plot.getBottom() - plot.getHeight() * zero), plot.getWidth(), 1.0f));
            }
            if (base.size() == (size_t) N && kind() != AuditionFx::Kind::voiceRestore)
            {
                g.setColour (warm().withMultipliedAlpha (0.75f));
                g.strokePath (pathOf (base), PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
            }
        }
        if (! live && ! curve.empty()) strokeCurve (g, curve, warm(), warm2());
    }

    /** Plugin esterno: tassello neutro con l'icona, produttore. */
    void drawPlugin (juce::Graphics& g) const
    {
        using namespace juce;
        const float s = jmin (36.0f, body.getHeight());
        const auto tile = Rectangle<float> (s, s).withY (body.getCentreY() - s * 0.5f).withX (body.getX());
        g.setColour (Colours::white.withAlpha (off() ? 0.03f : 0.06f));
        g.fillRoundedRectangle (tile, 9.0f);
        Ui::drawIcon (g, crashed ? "warning" : "plug", tile.reduced (s * 0.25f), crashed ? Palette::mute : Palette::textDim.withMultipliedAlpha (off() ? 0.6f : 1.0f));
        auto t = body.withTrimmedLeft (s + 11.0f).withSizeKeepingCentre (body.getWidth() - s - 11.0f, 32.0f);
        g.setColour (Palette::textDim.withMultipliedAlpha (off() ? 0.6f : 1.0f));
        g.setFont (FontOptions (11.5f));
        g.drawText ("Plugin esterno", t.removeFromTop (15.0f), Justification::centredLeft, true);
        g.setColour (Palette::text.withAlpha (off() ? 0.5f : 0.9f));
        g.setFont (FontOptions (13.0f));
        g.drawText (maker.isNotEmpty() ? maker : String ("Produttore non indicato"), t, Justification::centredLeft, true);
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxCard)
};
