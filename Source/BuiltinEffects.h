#pragma once
// Effetti integrati di BACKQUALIZER (non Audition): allargamento stereo, compressore multibanda, de-esser.
// Incluso da AuditionEffects.h (stesso namespace e stessa base EffectBase).

namespace AuditionFx
{
    //==============================================================================
    /** Filtro biquad trasposto (DF2T) per due canali, coefficienti da Biquad. */
    struct StereoBiquad
    {
        Biquad c;
        double s1[2] {}, s2[2] {};
        void reset() { s1[0] = s1[1] = s2[0] = s2[1] = 0.0; }
        /** Da chiamare una volta per blocco: se uno stato non e' finito (NaN/inf) lo azzera. */
        void sanitize() { if (! std::isfinite (s1[0]) || ! std::isfinite (s1[1]) || ! std::isfinite (s2[0]) || ! std::isfinite (s2[1])) reset(); }
        inline float process (float x, int ch)
        {
            const double y = c.b0 * x + s1[ch];
            s1[ch] = c.b1 * x - c.a1 * y + s2[ch];
            s2[ch] = c.b2 * x - c.a2 * y;
            return (float) y;
        }
    };

    /** Crossover Linkwitz-Riley 4° ordine (due Butterworth in serie): basse + alte = passa-tutto. */
    struct LR4
    {
        StereoBiquad lp[2], hp[2];
        void set (double sr, double f)
        {
            const double q = 1.0 / std::sqrt (2.0);
            lp[0].c = lp[1].c = Biquad::pass2 (sr, f, q, false);
            hp[0].c = hp[1].c = Biquad::pass2 (sr, f, q, true);
        }
        void reset() { for (auto& b : lp) b.reset(); for (auto& b : hp) b.reset(); }
        void sanitize() { for (auto& b : lp) b.sanitize(); for (auto& b : hp) b.sanitize(); }
        inline void split (float x, int ch, float& low, float& high)
        {
            low  = lp[1].process (lp[0].process (x, ch), ch);
            high = hp[1].process (hp[0].process (x, ch), ch);
        }
    };

    /** Passa-tutto equivalente a un LR4 (stessa fase): allinea la banda bassa quando le alte vengono divise ancora. */
    struct LR4AllPass
    {
        LR4 x;
        void set (double sr, double f) { x.set (sr, f); }
        void reset() { x.reset(); }
        void sanitize() { x.sanitize(); }
        inline float process (float in, int ch) { float l, h; x.split (in, ch, l, h); return l + h; }
    };

    //==============================================================================
    // Allargamento stereo
    //==============================================================================
    class StereoWider : public EffectBase
    {
    public:
        explicit StereoWider (const Info& i) : EffectBase (i)
        {
            width    = addFloat ("width", "Larghezza", 0.0f, 200.0f, 130.0f, "%", 0, 100.0f);
            bassMono = addBool ("bassMono", "Bassi in mono", true);
            bassFreq = addFloat ("bassFreq", "Bassi in mono sotto", 40.0f, 400.0f, 120.0f, "Hz", 0, 120.0f);
            outGain  = addFloat ("gain", "Guadagno di output", -12.0f, 12.0f, 0.0f, "dB", 1);
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr; hp.reset(); lastFreq = -1.0f; corr = 0.0;
            for (auto* x : { &gW, &gG, &gMono, &gFreq }) x->reset();
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int n = b.getNumSamples();
            const float w = width->get() * 0.01f, g = (float) fromDb (outGain->get());
            // controlli sfumati in circa 10 ms (la frequenza in ottave): niente scalini, con qualsiasi buffer
            const double ks = coef (glideMs, sampleRate), monoT = bassMono->get() ? 1.0 : 0.0, freqT = std::log2 ((double) bassFreq->get());
            bool moving = gW.start (w);
            moving = gG.start (g) || moving;
            if (b.getNumChannels() < 2)
            {
                // mono: niente da allargare, ma il guadagno di output vale comunque
                if (b.getNumChannels() == 1)
                    for (int i = 0; i < n; ++i) { gG.step (g, ks); b.setSample (0, i, b.getSample (0, i) * (float) gG.v); }
                return;
            }
            moving = gMono.start (monoT) || moving;
            if (gFreq.start (freqT)) moving = true;
            else if (bassFreq->get() != lastFreq) { lastFreq = bassFreq->get(); hp.c = Biquad::pass2 (sampleRate, lastFreq, 0.7071, true); }
            float wi = (float) gW.v, gi = (float) gG.v, mix = (float) gMono.v;
            auto* L = b.getWritePointer (0);
            auto* R = b.getWritePointer (1);
            double sLR = 0.0, sLL = 0.0, sRR = 0.0;
            for (int i = 0; i < n; ++i)
            {
                if (moving)
                {
                    moving = gW.step (w, ks);
                    moving = gG.step (g, ks) || moving;
                    moving = gMono.step (monoT, ks) || moving;
                    if (gFreq.step (freqT, ks))
                    {
                        moving = true;
                        lastFreq = gFreq.v == freqT ? bassFreq->get() : (float) std::exp2 (gFreq.v);
                        hp.c = Biquad::pass2 (sampleRate, lastFreq, 0.7071, true);
                    }
                    wi = (float) gW.v; gi = (float) gG.v; mix = (float) gMono.v;
                }
                const float m = 0.5f * (L[i] + R[i]);
                float s = 0.5f * (L[i] - R[i]);
                // sotto la frequenza scelta resta solo il centro. Il filtro gira sempre: all'accensione e' gia' a regime
                const float cut = hp.process (s, 0);
                s = mix == 1.0f ? cut : s + mix * (cut - s);
                s *= wi;
                L[i] = (m + s) * gi;
                R[i] = (m - s) * gi;
                sLR += (double) L[i] * R[i]; sLL += (double) L[i] * L[i]; sRR += (double) R[i] * R[i];
            }
            // correlazione L/R per il misuratore (+1 mono, 0 molto largo, <0 fase invertita)
            const double den = std::sqrt (sLL * sRR);
            if (den > 1.0e-9) corr = 0.8 * corr + 0.2 * (sLR / den);
            meterA = (float) corr;
            hp.sanitize();
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *width, *bassFreq, *outGain;
        AudioParameterBool* bassMono;

    private:
        double sampleRate = 48000.0, corr = 0.0;
        StereoBiquad hp;
        float lastFreq = -1.0f;
        Glide gW, gG, gMono, gFreq;
    };

    //==============================================================================
    // Compressore multibanda (3 bande, crossover Linkwitz-Riley)
    //==============================================================================
    class MultibandCompressor : public EffectBase
    {
    public:
        static constexpr int numBands = 3;

        explicit MultibandCompressor (const Info& i) : EffectBase (i)
        {
            xLow  = addFloat ("xLow",  "Incrocio basse/medie", 40.0f, 1000.0f, 200.0f, "Hz", 0, 200.0f);
            xHigh = addFloat ("xHigh", "Incrocio medie/alte", 1000.0f, 16000.0f, 3000.0f, "Hz", 0, 4000.0f);
            const char* names[] = { "Basse", "Medie", "Alte" };
            const float thrDef[] = { -24.0f, -20.0f, -22.0f };
            for (int k = 0; k < numBands; ++k)
            {
                const String id (k), nm (names[k]);
                band[k].threshold = addFloat ("thr" + id, nm + " soglia", -60.0f, 0.0f, thrDef[k], "dB", 1);
                band[k].ratio     = addFloat ("ratio" + id, nm + " rapporto", 1.0f, 20.0f, 3.0f, ":1", 1, 4.0f);
                band[k].attack    = addFloat ("att" + id, nm + " attacco", 0.1f, 200.0f, k == 0 ? 20.0f : 5.0f, "ms", 1, 20.0f);
                band[k].release   = addFloat ("rel" + id, nm + " rilascio", 10.0f, 2000.0f, k == 0 ? 250.0f : 120.0f, "ms", 0, 200.0f);
                band[k].gain      = addFloat ("gain" + id, nm + " guadagno", -18.0f, 18.0f, 0.0f, "dB", 1);
                band[k].bypass    = addBool ("byp" + id, nm + " esclusa", false);
            }
            outGain = addFloat ("out", "Guadagno di output", -18.0f, 18.0f, 0.0f, "dB", 1);
            knee = addFloat ("knee", "Ginocchio (knee)", 0.0f, 24.0f, 6.0f, "dB", 1);
            lookahead = addFloat ("lookahead", "Look-ahead", 0.0f, 10.0f, 0.0f, "ms", 1);
            latency.watch (lookahead);
        }

        /** Curva del compressore con ginocchio morbido: riduzione (dB, <= 0) per un livello "over" dB sopra la soglia. */
        static double gainComputer (double over, double slope, double kneeDb)
        {
            if (kneeDb > 0.01 && std::abs (over) <= kneeDb * 0.5)
            {
                const double x = over + kneeDb * 0.5;
                return slope * x * x / (2.0 * kneeDb);
            }
            return over > 0.0 ? over * slope : 0.0;
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            // ritardo per il look-ahead (massimo 10 ms): memoria preparata qui, mai nel thread audio
            delaySize = (int) std::ceil (sr * 0.010) + 2;
            for (auto& b : delayLine) b.assign ((size_t) delaySize, 0.0f);
            delayPos = 0;
            lastLookahead = -1;
            x1.reset(); x2.reset(); ap.reset();
            lastLow = lastHigh = -1.0f;
            for (auto& b : band) b.gr = 0.0;
            for (auto& x : gl) x.reset();
            fadePos = -1; fadeLen = jmax (1, (int) std::lround (0.012 * sr));
            latency.update();   // latenza corretta gia' prima del primo blocco
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            const float nyq = (float) sampleRate * 0.45f;   // i filtri restano stabili anche a frequenze di campionamento basse
            const float fl = jmin (xLow->get(), nyq * 0.6f), fh = jmin (jmax (xHigh->get(), fl * 1.5f), nyq);
            // tutti i controlli sfumati in circa 10 ms (gli incroci in ottave, i filtri seguono campione per campione)
            double tgt[numGlides];
            tgt[gLow] = std::log2 ((double) fl); tgt[gHigh] = std::log2 ((double) fh);
            tgt[gOut] = outGain->get(); tgt[gKnee] = knee->get();
            for (size_t k = 0; k < (size_t) numBands; ++k)
            {
                double* t = tgt + gBand + k * perBand;
                t[bThr] = band[k].threshold->get();
                t[bSlope] = 1.0 / jmax (1.0f, band[k].ratio->get()) - 1.0;
                t[bAtk] = band[k].attack->get();
                t[bRel] = band[k].release->get();
                t[bGain] = band[k].gain->get();
                t[bOn] = band[k].bypass->get() ? 0.0 : 1.0;
            }
            bool moving = false;
            for (size_t k = 0; k < numGlides; ++k) moving = gl[k].start (tgt[k]) || moving;
            const double ks = coef (glideMs, sampleRate);
            auto setLow  = [&] (float f) { if (f != lastLow)  { lastLow = f;  x1.set (sampleRate, f); } };
            auto setHigh = [&] (float f) { if (f != lastHigh) { lastHigh = f; x2.set (sampleRate, f); ap.set (sampleRate, f); } };
            auto freqOf = [&] (size_t k, float f) { return gl[k].v == tgt[k] ? f : (float) std::exp2 (gl[k].v); };
            double thr[numBands], slope[numBands], ca[numBands], cr[numBands], mk[numBands], on[numBands], kneeDb = 0.0;
            float out = 1.0f;
            auto refresh = [&]
            {
                setLow (freqOf (gLow, fl)); setHigh (freqOf (gHigh, fh));
                out = (float) fromDb (gl[gOut].v); kneeDb = gl[gKnee].v;
                for (size_t k = 0; k < (size_t) numBands; ++k)
                {
                    const Glide* g = gl.data() + gBand + k * perBand;
                    thr[k] = g[bThr].v; slope[k] = g[bSlope].v; mk[k] = g[bGain].v; on[k] = g[bOn].v;
                    ca[k] = coef (g[bAtk].v, sampleRate); cr[k] = coef (g[bRel].v, sampleRate);
                }
            };
            refresh();
            // look-ahead: le bande escono in ritardo di L campioni, il rilevatore guarda il segnale "in anticipo"
            // la latenza la dichiara il thread dei messaggi (LatencyFollower): qui si legge soltanto
            if (lookaheadFromParams() != latency.get()) latency.requestUpdate();
            const int L = jlimit (0, delaySize - 1, latency.get());
            if (lastLookahead < 0) lastLookahead = L;
            float minGr[numBands] = { 0, 0, 0 };
            float* ch[2] = { b.getWritePointer (0), b.getWritePointer (nc > 1 ? 1 : 0) };

            for (int i = 0; i < n; ++i)
            {
                if (moving)
                {
                    moving = false;
                    for (size_t k = 0; k < numGlides; ++k) moving = gl[k].step (tgt[k], ks) || moving;
                    refresh();
                }
                float s[numBands][2] {};
                float pk[numBands] {};
                for (int c = 0; c < nc; ++c)
                {
                    float low, rest, mid, high;
                    x1.split (ch[c][i], c, low, rest);
                    x2.split (rest, c, mid, high);
                    low = ap.process (low, c);   // stessa fase delle altre due bande
                    s[0][c] = low; s[1][c] = mid; s[2][c] = high;
                    for (int k = 0; k < numBands; ++k) pk[k] = jmax (pk[k], std::abs (s[k][c]));
                }
                float g[numBands];
                for (int k = 0; k < numBands; ++k)
                {
                    if (on[k] <= 0.0) { g[k] = 1.0f; band[k].gr = 0.0; continue; }
                    const double over = dB (pk[k]) - thr[k];
                    const double target = gainComputer (over, slope[k], kneeDb);
                    band[k].gr = target + (target < band[k].gr ? ca[k] : cr[k]) * (band[k].gr - target);
                    g[k] = (float) fromDb ((band[k].gr + mk[k]) * on[k]);   // banda esclusa o reinserita: guadagno verso 0 dB e ritorno
                    minGr[k] = jmin (minGr[k], (float) band[k].gr);
                }
                // linea di ritardo circolare per banda e canale: scritta sempre, cosi' accendendo il look-ahead c'e' gia' l'audio
                for (int c = 0; c < nc; ++c)
                    for (int k = 0; k < numBands; ++k)
                        delayLine[(size_t) (c * numBands + k)][(size_t) delayPos] = s[k][c];
                // look-ahead cambiato: uscita vecchia e nuova in dissolvenza
                if (L != lastLookahead && fadePos < 0) { oldLookahead = lastLookahead; lastLookahead = L; fadePos = 0; }
                if (lastLookahead > 0 || fadePos >= 0)
                {
                    const size_t rd = (size_t) ((delayPos - lastLookahead + delaySize) % delaySize);
                    const size_t ro = (size_t) ((delayPos - oldLookahead + delaySize) % delaySize);
                    const float w = fadePos >= 0 ? fadeWeight (fadePos, fadeLen) : 1.0f;
                    for (int c = 0; c < nc; ++c)
                        for (int k = 0; k < numBands; ++k)
                        {
                            const auto& line = delayLine[(size_t) (c * numBands + k)];
                            s[k][c] = w == 1.0f ? line[rd] : line[ro] + w * (line[rd] - line[ro]);
                        }
                    if (fadePos >= 0 && ++fadePos >= fadeLen) fadePos = -1;
                }
                if (++delayPos >= delaySize) delayPos = 0;
                for (int c = 0; c < nc; ++c)
                    ch[c][i] = (s[0][c] * g[0] + s[1][c] * g[1] + s[2][c] * g[2]) * out;
            }
            meterA = minGr[0]; meterB = minGr[1]; meterC = minGr[2];
            // protezione: stati non finiti (NaN/inf) azzerati una volta per blocco
            x1.sanitize(); x2.sanitize(); ap.sanitize();
            for (auto& bd : band) if (! std::isfinite (bd.gr)) bd.gr = 0.0;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        struct Band
        {
            AudioParameterFloat *threshold = nullptr, *ratio = nullptr, *attack = nullptr, *release = nullptr, *gain = nullptr;
            AudioParameterBool* bypass = nullptr;
            double gr = 0.0;
        } band[numBands];
        AudioParameterFloat *xLow, *xHigh, *outGain, *knee, *lookahead;

    private:
        double sampleRate = 48000.0;
        std::vector<float> delayLine[2 * numBands];
        int delaySize = 1, delayPos = 0, lastLookahead = -1;
        LR4 x1, x2;
        LR4AllPass ap;
        float lastLow = -1.0f, lastHigh = -1.0f;
        int oldLookahead = 0, fadePos = -1, fadeLen = 1;   // dissolvenza del look-ahead (campioni); -1 = nessuna
        // valori sfumati: incroci, uscita e ginocchio, poi sei per banda
        enum : size_t { gLow, gHigh, gOut, gKnee, gBand };
        enum : size_t { bThr, bSlope, bAtk, bRel, bGain, bOn, perBand };
        static constexpr size_t numGlides = (size_t) gBand + (size_t) numBands * (size_t) perBand;
        std::array<Glide, numGlides> gl;

        int lookaheadFromParams() const
        {
            return jlimit (0, jmax (0, delaySize - 1), (int) std::round (lookahead->get() * 0.001 * sampleRate));
        }
        LatencyFollower latency { *this, [this] { return lookaheadFromParams(); }, 0 };
    };

    //==============================================================================
    // De-esser
    //==============================================================================
    class DeEsser : public EffectBase
    {
    public:
        explicit DeEsser (const Info& i) : EffectBase (i)
        {
            freq      = addFloat ("freq", "Inizio banda", 2000.0f, 12000.0f, 5000.0f, "Hz", 0, 6000.0f);
            threshold = addFloat ("threshold", "Soglia (classica)", -60.0f, 0.0f, -30.0f, "dB", 1);
            range     = addFloat ("range", "Riduzione massima", 0.0f, 24.0f, 10.0f, "dB", 1);
            mode      = addChoice ("mode", "Modo", { "Solo sibilanti (banda)", "Tutto il segnale" }, 0);
            listen    = addBool ("listen", "Ascolta cosa viene tolto", false);
            freqHi    = addFloat ("freqHi", "Fine banda", 6000.0f, 20000.0f, 12000.0f, "Hz", 0, 11000.0f);
            detect    = addChoice ("detect", "Rilevamento", { "Intelligente (indipendente dal volume)", "Classico (soglia fissa)" }, 0);
            sens      = addFloat ("sens", juce::String (u8"Sensibilit\u00e0"), 0.0f, 100.0f, 50.0f, "%", 0);
        }

        /** Rilevamento intelligente: di quanti dB la banda delle "s" deve superare il resto della voce per intervenire. */
        static double relThresholdFor (double sensitivity) { return 6.0 - 0.24 * sensitivity; }   // 0% -> +6 dB, 50% -> -6 dB, 100% -> -18 dB

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            // FIR a fase lineare: transizione di circa 1 kHz a qualsiasi frequenza della scheda
            taps = juce::jlimit (63, 511, (int) std::lround (191.0 * sr / 48000.0) | 1);
            half = (taps - 1) / 2;
            h.assign ((size_t) taps, 0.0f);
            for (auto& x : hist) x.assign ((size_t) (2 * taps), 0.0f);
            pos = 0;
            lastF1 = lastF2 = -1.0f;
            detBand.reset(); detBand2.reset(); detLow.reset(); detLow2.reset();
            eBand = eRest = 0.0; gr = 0.0;
            bandMix = soloMix = -1.0f;
            setLatencySamples (half);   // look-ahead: il rilevatore vede il segnale prima di quando viene corretto
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            updateFilters (b.getNumSamples());
            const bool intelligent = detect->getIndex() == 0, band = mode->getIndex() == 0, solo = listen->get();
            const double maxRed = range->get(), thr = threshold->get(), relThr = relThresholdFor (sens->get());
            const double cE = coef (1.5, sampleRate);                  // energie: circa 1,5 ms
            const double ca = coef (0.5, sampleRate), cr = coef (50.0, sampleRate);
            // modo e ascolto passano in 10 ms: niente click quando si premono
            const float bandT = band ? 1.0f : 0.0f, soloT = solo ? 1.0f : 0.0f, mixStep = (float) (1.0 / (0.010 * sampleRate));
            if (bandMix < 0.0f) { bandMix = bandT; soloMix = soloT; }
            float minGr = 0.0f, act = -100.0f;
            for (int i = 0; i < n; ++i)
            {
                bandMix += jlimit (-mixStep, mixStep, bandT - bandMix);
                soloMix += jlimit (-mixStep, mixStep, soloT - soloMix);
                // rilevatore (IIR, senza ritardo) sul segnale in ingresso: banda delle "s" e resto della voce
                double pb = 0.0, pr = 0.0;
                for (int c = 0; c < nc; ++c)
                {
                    const float x = b.getSample (c, i);
                    const float bb = detBand2.process (detBand.process (x, c), c);
                    const float lo = detLow2.process (detLow.process (x, c), c);
                    pb = jmax (pb, (double) bb * bb);
                    pr = jmax (pr, (double) lo * lo);
                }
                eBand = pb + cE * (eBand - pb);
                eRest = pr + cE * (eRest - pr);
                const double bandDb = 10.0 * std::log10 (eBand + 1.0e-20) + 3.0;   // ~ dB di picco di una sinusoide

                double target = 0.0;
                if (intelligent)
                {
                    // quanto le "s" dominano sul resto: non dipende dal volume della voce
                    const double rel = 10.0 * std::log10 ((eBand + 1.0e-20) / (eRest + 1.0e-12));
                    const double over = softOver (rel - relThr, 4.0);
                    if (bandDb > -60.0) target = -jmin (maxRed, over);
                    act = jmax (act, (float) (rel - relThr));
                }
                else
                {
                    const double over = softOver (bandDb - thr, 4.0);
                    target = -jmin (maxRed, over * 0.75);
                    act = jmax (act, (float) (bandDb - thr));
                }
                gr = target + (target < gr ? ca : cr) * (gr - target);
                const float g = (float) fromDb (gr), cut = 1.0f - g;

                // percorso audio: banda delle "s" con FIR a fase lineare; alto + resto = ingresso ritardato, esatto
                for (int c = 0; c < nc; ++c)
                {
                    auto& hb = hist[c];
                    const float x = b.getSample (c, i);
                    hb[(size_t) pos] = x;
                    hb[(size_t) (pos + taps)] = x;
                    const float* w = hb.data() + pos + 1;   // i "taps" campioni piu' recenti, dal piu' vecchio
                    const float xd = w[half];
                    if (cut < 1.0e-5f && soloMix <= 0.0f) { b.setSample (c, i, xd); continue; }   // nessuna riduzione: niente filtro da calcolare
                    // FIR simmetrico: coppie di campioni sommate prima della moltiplicazione (meta' delle moltiplicazioni)
                    float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
                    int k = 0;
                    for (; k + 3 < half; k += 4)
                    {
                        s0 += h[(size_t) k]     * (w[k]     + w[taps - 1 - k]);
                        s1 += h[(size_t) k + 1] * (w[k + 1] + w[taps - 2 - k]);
                        s2 += h[(size_t) k + 2] * (w[k + 2] + w[taps - 3 - k]);
                        s3 += h[(size_t) k + 3] * (w[k + 3] + w[taps - 4 - k]);
                    }
                    for (; k < half; ++k) s0 += h[(size_t) k] * (w[k] + w[taps - 1 - k]);
                    const float s = s0 + s1 + s2 + s3 + h[(size_t) half] * xd;
                    const float removed = cut * (xd + bandMix * (s - xd));   // banda delle "s" oppure tutto il segnale
                    b.setSample (c, i, xd - removed + soloMix * (2.0f * removed - xd));
                }
                if (++pos >= taps) pos = 0;
                minGr = jmin (minGr, (float) gr);
            }
            meterA = minGr;
            meterB = act;   // quanto si e' sopra la soglia (dB), per l'indicatore dell'editor
            // protezione: stati non finiti (NaN/inf) azzerati una volta per blocco
            detBand.sanitize(); detBand2.sanitize(); detLow.sanitize(); detLow2.sanitize();
            if (! std::isfinite (eBand) || ! std::isfinite (eRest) || ! std::isfinite (gr)) eBand = eRest = gr = 0.0;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *freq, *threshold, *range, *freqHi, *sens;
        AudioParameterChoice *mode, *detect;
        AudioParameterBool* listen;

    private:
        static double softOver (double over, double knee)
        {
            if (over <= -knee * 0.5) return 0.0;
            if (over >= knee * 0.5) return over;
            const double x = over + knee * 0.5;
            return x * x / (2.0 * knee);
        }

        /** Ricalcola FIR e rilevatore se cambiano le frequenze; mentre si muovono al massimo ogni ~20 ms
            (a parametri fermi il risultato finale e' lo stesso: l'ultimo valore viene sempre applicato). */
        void updateFilters (int numSamples)
        {
            const double nyq = sampleRate * 0.5;
            const float f1 = (float) jmin ((double) freq->get(), nyq * 0.8);
            const float f2 = (float) jmax ((double) f1 * 1.15, jmin ((double) freqHi->get(), nyq * 0.98));
            samplesSinceFir = jmin (samplesSinceFir + numSamples, 1 << 30);
            if (f1 == lastF1 && f2 == lastF2) return;
            if (lastF1 >= 0.0f && samplesSinceFir < roundToInt (0.02 * sampleRate)) return;
            samplesSinceFir = 0;
            lastF1 = f1; lastF2 = f2;
            // passa-banda f1..f2 (oltre ~0,95 di Nyquist diventa un passa-alto) a finestra di Blackman
            const bool toTop = f2 >= nyq * 0.95;
            const double w1 = MathConstants<double>::twoPi * f1 / sampleRate, w2 = MathConstants<double>::twoPi * f2 / sampleRate;
            for (int k = 0; k < taps; ++k)
            {
                const int m = k - half;
                const double hp = m == 0 ? (toTop ? 1.0 : w2 / MathConstants<double>::pi) - w1 / MathConstants<double>::pi
                                         : ((toTop ? (m == 0 ? 1.0 : 0.0) : std::sin (w2 * m) / (MathConstants<double>::pi * m)) - std::sin (w1 * m) / (MathConstants<double>::pi * m));
                const double win = 0.42 - 0.5 * std::cos (MathConstants<double>::twoPi * k / (taps - 1)) + 0.08 * std::cos (2.0 * MathConstants<double>::twoPi * k / (taps - 1));
                h[(size_t) k] = (float) (hp * win);
            }
            // rilevatore: banda f1..f2 e "resto della voce" sotto f1 (Butterworth del 4o ordine)
            detBand.c  = Biquad::pass2 (sampleRate, f1, 0.5412, true);
            detBand2.c = toTop ? Biquad::pass2 (sampleRate, f1, 1.3066, true) : Biquad::pass2 (sampleRate, f2, 0.7071, false);
            detLow.c   = Biquad::pass2 (sampleRate, jmin ((double) f1 * 0.7, 4000.0), 0.5412, false);
            detLow2.c  = Biquad::pass2 (sampleRate, jmin ((double) f1 * 0.7, 4000.0), 1.3066, false);
        }

        double sampleRate = 48000.0, eBand = 0.0, eRest = 0.0, gr = 0.0;
        int taps = 191, half = 95, pos = 0;
        std::vector<float> h, hist[2];
        StereoBiquad detBand, detBand2, detLow, detLow2;
        float lastF1 = -1.0f, lastF2 = -1.0f;
        float bandMix = -1.0f, soloMix = -1.0f;   // -1 = da impostare al primo blocco
        int samplesSinceFir = 0;   // campioni dall'ultimo ricalcolo della FIR
    };
}
