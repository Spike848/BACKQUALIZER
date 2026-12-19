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
            for (auto& b : lp) b.c = Biquad::pass2 (sr, f, q, false);
            for (auto& b : hp) b.c = Biquad::pass2 (sr, f, q, true);
        }
        void reset() { for (auto& b : lp) b.reset(); for (auto& b : hp) b.reset(); }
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

        void prepareToPlay (double sr, int) override { sampleRate = sr; hp.reset(); lastFreq = -1.0f; corr = 0.0; }

        void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
        {
            if (b.getNumChannels() < 2) return;
            const int n = b.getNumSamples();
            if (bassFreq->get() != lastFreq)
            {
                lastFreq = bassFreq->get();
                hp.c = Biquad::pass2 (sampleRate, lastFreq, 0.7071, true);
            }
            const float w = width->get() * 0.01f, g = (float) fromDb (outGain->get());
            const bool mono = bassMono->get();
            auto* L = b.getWritePointer (0);
            auto* R = b.getWritePointer (1);
            double sLR = 0.0, sLL = 0.0, sRR = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (L[i] + R[i]);
                float s = 0.5f * (L[i] - R[i]);
                if (mono) s = hp.process (s, 0);   // sotto la frequenza scelta resta solo il centro
                s *= w;
                L[i] = (m + s) * g;
                R[i] = (m - s) * g;
                sLR += (double) L[i] * R[i]; sLL += (double) L[i] * L[i]; sRR += (double) R[i] * R[i];
            }
            // correlazione L/R per il misuratore (+1 mono, 0 molto largo, <0 fase invertita)
            const double den = std::sqrt (sLL * sRR);
            if (den > 1.0e-9) corr = 0.8 * corr + 0.2 * (sLR / den);
            meterA = (float) corr;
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
                band[k].ratio     = addFloat ("ratio" + id, nm + " rapporto", 1.0f, 20.0f, 3.0f, "x:1", 1, 4.0f);
                band[k].attack    = addFloat ("att" + id, nm + " attacco", 0.1f, 200.0f, k == 0 ? 20.0f : 5.0f, "ms", 1, 20.0f);
                band[k].release   = addFloat ("rel" + id, nm + " rilascio", 10.0f, 2000.0f, k == 0 ? 250.0f : 120.0f, "ms", 0, 200.0f);
                band[k].gain      = addFloat ("gain" + id, nm + " guadagno", -18.0f, 18.0f, 0.0f, "dB", 1);
                band[k].bypass    = addBool ("byp" + id, nm + " esclusa", false);
            }
            outGain = addFloat ("out", "Guadagno di output", -18.0f, 18.0f, 0.0f, "dB", 1);
            knee = addFloat ("knee", "Ginocchio (knee)", 0.0f, 24.0f, 6.0f, "dB", 1);
            lookahead = addFloat ("lookahead", "Look-ahead", 0.0f, 10.0f, 0.0f, "ms", 1);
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
        }

        void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            const float nyq = (float) sampleRate * 0.45f;   // i filtri restano stabili anche a frequenze di campionamento basse
            const float fl = jmin (xLow->get(), nyq * 0.6f), fh = jmin (jmax (xHigh->get(), fl * 1.5f), nyq);
            if (fl != lastLow || fh != lastHigh)
            {
                lastLow = fl; lastHigh = fh;
                x1.set (sampleRate, fl);
                x2.set (sampleRate, fh);
                ap.set (sampleRate, fh);
            }
            double thr[numBands], slope[numBands], ca[numBands], cr[numBands], mk[numBands];
            bool byp[numBands];
            for (int k = 0; k < numBands; ++k)
            {
                thr[k] = band[k].threshold->get();
                slope[k] = 1.0 / jmax (1.0f, band[k].ratio->get()) - 1.0;
                ca[k] = coef (band[k].attack->get(), sampleRate);
                cr[k] = coef (band[k].release->get(), sampleRate);
                mk[k] = band[k].gain->get();
                byp[k] = band[k].bypass->get();
            }
            const float out = (float) fromDb (outGain->get());
            const double kneeDb = knee->get();
            // look-ahead: le bande escono in ritardo di L campioni, il rilevatore guarda il segnale "in anticipo"
            const int L = jlimit (0, delaySize - 1, (int) std::round (lookahead->get() * 0.001 * sampleRate));
            if (L != lastLookahead) { lastLookahead = L; setLatencySamples (L); }
            float minGr[numBands] = { 0, 0, 0 };
            float* ch[2] = { b.getWritePointer (0), b.getWritePointer (nc > 1 ? 1 : 0) };

            for (int i = 0; i < n; ++i)
            {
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
                    if (byp[k]) { g[k] = 1.0f; band[k].gr = 0.0; continue; }
                    const double over = dB (pk[k]) - thr[k];
                    const double target = gainComputer (over, slope[k], kneeDb);
                    band[k].gr = target + (target < band[k].gr ? ca[k] : cr[k]) * (band[k].gr - target);
                    g[k] = (float) fromDb (band[k].gr + mk[k]);
                    minGr[k] = jmin (minGr[k], (float) band[k].gr);
                }
                if (L > 0)
                {
                    // linea di ritardo circolare per banda e canale
                    const int rd = (delayPos - L + delaySize) % delaySize;
                    for (int c = 0; c < nc; ++c)
                        for (int k = 0; k < numBands; ++k)
                        {
                            auto& line = delayLine[(size_t) (c * numBands + k)];
                            line[(size_t) delayPos] = s[k][c];
                            s[k][c] = line[(size_t) rd];
                        }
                    delayPos = (delayPos + 1) % delaySize;
                }
                for (int c = 0; c < nc; ++c)
                    ch[c][i] = (s[0][c] * g[0] + s[1][c] * g[1] + s[2][c] * g[2]) * out;
            }
            meterA = minGr[0]; meterB = minGr[1]; meterC = minGr[2];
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
    };

    //==============================================================================
    // De-esser
    //==============================================================================
    class DeEsser : public EffectBase
    {
    public:
        explicit DeEsser (const Info& i) : EffectBase (i)
        {
            freq      = addFloat ("freq", "Frequenza", 2000.0f, 12000.0f, 6000.0f, "Hz", 0, 6000.0f);
            threshold = addFloat ("threshold", "Soglia", -60.0f, 0.0f, -30.0f, "dB", 1);
            range     = addFloat ("range", "Riduzione massima", 0.0f, 24.0f, 10.0f, "dB", 1);
            mode      = addChoice ("mode", "Modo", { "Solo sibilanti (banda)", "Tutto il segnale" }, 0);
            listen    = addBool ("listen", "Ascolta le sibilanti", false);
        }

        void prepareToPlay (double sr, int) override { sampleRate = sr; side.reset(); shelf.reset(); shelf.c = {}; shelfDb = 0.0; env = 0.0; gr = 0.0; lastFreq = -1.0f; }

        void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (freq->get() != lastFreq)
            {
                lastFreq = freq->get();
                side.c = Biquad::pass2 (sampleRate, jmin (lastFreq * 0.8, sampleRate * 0.45), 0.7071, true);   // rilevatore: sopra la frequenza delle "s"
                shelfFreq = jmin ((double) lastFreq * 0.6, sampleRate * 0.4);
                shelfDb = 1.0e9;   // ricalcola
            }
            const double thr = threshold->get(), maxRed = range->get();
            const double ca = coef (0.5, sampleRate), cr = coef (60.0, sampleRate);
            const double envA = coef (0.2, sampleRate), envR = coef (20.0, sampleRate);
            const bool band = mode->getIndex() == 0, solo = listen->get();
            float minGr = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                float det = 0.0f;
                float hi[2] {};
                for (int c = 0; c < nc; ++c)
                {
                    hi[c] = side.process (b.getSample (c, i), c);   // banda delle "s" (rilevatore e ascolto)
                    det = jmax (det, std::abs (hi[c]));
                }
                env = det + (det > env ? envA : envR) * (env - det);
                const double over = dB (env) - thr;
                const double target = over > 0.0 ? -jmin (maxRed, over * 0.75) : 0.0;   // circa 4:1, limitata
                gr = target + (target < gr ? ca : cr) * (gr - target);
                const float g = (float) fromDb (gr);
                // modo banda: scaffale sulle alte la cui attenuazione segue la riduzione (aggiornato ogni 8 campioni):
                // alla frequenza scelta e sopra si toglie davvero la "riduzione" indicata, sotto non cambia nulla
                if (band && ! solo && (i & 7) == 0 && std::abs (gr - shelfDb) > 0.05)
                {
                    shelfDb = gr;
                    shelf.c = Biquad::highShelf2 (sampleRate, shelfFreq, gr);
                }
                for (int c = 0; c < nc; ++c)
                {
                    const float x = b.getSample (c, i);
                    float y;
                    if (solo)      y = band ? hi[c] * g : hi[c];
                    else if (band) y = shelf.process (x, c);
                    else           y = x * g;
                    b.setSample (c, i, y);
                }
                minGr = jmin (minGr, (float) gr);
            }
            meterA = minGr;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *freq, *threshold, *range;
        AudioParameterChoice* mode;
        AudioParameterBool* listen;

    private:
        double sampleRate = 48000.0, env = 0.0, gr = 0.0;
        StereoBiquad side, shelf;
        double shelfFreq = 4000.0, shelfDb = 0.0;
        float lastFreq = -1.0f;
    };
}
