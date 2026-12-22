#pragma once
// Correzione intonazione (autotune): rileva l'intonazione della voce (YIN su un segnale filtrato e decimato, con
// rifinitura a piena frequenza), sceglie la nota piu' vicina della scala e sposta l'intonazione nel tempo con due
// testine su una linea di ritardo: le giunte sono lunghe un periodo della voce e cadono dove il segnale combacia,
// cosi' non si sentono e la latenza resta di pochi millisecondi (niente FFT). Incluso da AuditionEffects.h.

namespace AuditionFx
{
    class PitchCorrector : public EffectBase
    {
    public:
        explicit PitchCorrector (const Info& i) : EffectBase (i)
        {
            key       = addChoice ("key", juce::String (u8"Tonalit\u00e0"), keyNames(), 0);
            scale     = addChoice ("scale", "Scala", scaleNames(), 0);
            speed     = addFloat ("speed", "Retune speed", -3.0f, 400.0f, 20.0f, "ms", 1, 30.0f);
            sustain   = addFloat ("sustain", "Sustain", -100.0f, 100.0f, 0.0f, "", 0);
            amount    = addFloat ("amount", "Amount", 0.0f, 100.0f, 100.0f, "%", 0);
            stabilizer = addChoice ("stabilizer", "Note stabilizer", { "Nessuno", "Breve", "Medio", "Lungo" }, 0);
            tolerance = addFloat ("tolerance", "Tolleranza (flex)", 0.0f, 50.0f, 0.0f, "cent", 0);
            refA      = addFloat ("ref", "Riferimento La", 415.0f, 466.0f, 440.0f, "Hz", 1);
            range     = addChoice ("range", "Voce", { "Grave (da 55 Hz)", "Media (da 75 Hz)", "Acuta (da 120 Hz)" }, 1);
            outGain   = addFloat ("gain", "Guadagno di output", -24.0f, 24.0f, 0.0f, "dB", 1);
            // note attive della scala "Personalizzata" (come i tasti di MetaTune): nomi assoluti, C = bit 0
            for (int k = 0; k < 12; ++k) notes[(size_t) k] = addBool ("note" + String (k), "Nota " + noteClass (k), true);
            dblMix    = addFloat ("dblMix", "Doubler - Mix", 0.0f, 100.0f, 0.0f, "%", 0);
            dblWidth  = addFloat ("dblWidth", "Doubler - Ampiezza", 0.0f, 100.0f, 70.0f, "%", 0);
            latency.watch (range);
        }

        static StringArray keyNames() { return { "C", "C# / Db", "D", "D# / Eb", "E", "F", "F# / Gb", "G", "G# / Ab", "A", "A# / Bb", "B" }; }
        static StringArray scaleNames()
        {
            return { "Cromatica", "Maggiore (major)", "Minore naturale (minor)", "Minore armonica", "Maggiore armonica", "Minore melodica",
                     "Pentatonica maggiore", "Pentatonica minore", "Blues", "Dorica", "Frigia", "Lidia", "Misolidia", "Locria",
                     "Personalizzata (note attive)" };
        }
        /** Note della scala (bit 0 = tonica). */
        static int scaleMask (int s)
        {
            static const std::array<std::initializer_list<int>, 14> steps { {
                { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 },
                { 0, 2, 4, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 11 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 3, 5, 6, 7, 10 }, { 0, 2, 3, 5, 7, 9, 10 },
                { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 1, 3, 5, 6, 8, 10 } } };
            int m = 0;
            for (int k : steps[(size_t) jlimit (0, 13, s)]) m |= 1 << k;
            return m;
        }
        static constexpr int customScale = 14;
        static String noteClass (int k) { static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[((k % 12) + 12) % 12]; }
        /** Note permesse come classi assolute (bit 0 = C), dalla scala o dai tasti della scala personalizzata. */
        int activeNotes() const
        {
            const int s = scale->getIndex();
            if (s == customScale)
            {
                int m = 0;
                for (int k = 0; k < 12; ++k) if (notes[(size_t) k]->get()) m |= 1 << k;
                return m;
            }
            const int rel = scaleMask (s), root = key->getIndex();
            int m = 0;
            for (int k = 0; k < 12; ++k) if ((rel >> k) & 1) m |= 1 << ((k + root) % 12);
            return m;
        }
        static String noteName (double midi)
        {
            static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int k = (int) std::round (midi);
            return String (n[((k % 12) + 12) % 12]) + String (k / 12 - 1);
        }

        /** Frequenza piu' bassa rilevata per la gamma scelta. */
        static double minFreq (int rg) { return rg == 0 ? 55.0 : rg == 2 ? 120.0 : 75.0; }
        /** Ritardo centrale delle testine (= latenza): oscillano di +-mezzo periodo, piu' quanto si muovono in una giunta. */
        int centreFor (int rg) const
        {
            const double tMax = sampleRate / minFreq (rg);
            return (int) std::ceil (0.6 * tMax + maxDrift * fadeMaxFor (sampleRate) + 6.0);
        }
        static double fadeMaxFor (double sr) { return 0.006 * sr; }
        /** Correzione massima (semitoni): un'ottava, piu' di quanto possa servire con qualsiasi scala o nota attiva. */
        static constexpr double maxSemis = 12.0;
        /** Margine del centro per le correzioni comuni (fino a 2,5 semitoni, 2^(2,5/12) - 1); quelle piu' ampie
            anticipano le giunte (vedi maybeSplice), cosi' la latenza resta bassa per tutti. */
        static constexpr double maxDrift = 0.156;
        /** Periodo massimo (campioni) che il centro attuale permette: deriva dal centro in uso, non dal parametro. */
        double tMaxForCentre() const { return jmax (32.0, ((double) centre - maxDrift * fadeMaxFor (sampleRate) - 6.0) / 0.6); }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            sincTable();   // calcolata qui, mai nel thread audio
            const double tMaxAll = sr / 50.0;
            const int need = (int) (4.0 * tMaxAll) + 2048;
            int size = 1; while (size < need) size <<= 1;
            mask = size - 1;
            for (auto& b : buf) b.assign ((size_t) size, 0.0f);
            mono.assign ((size_t) size, 0.0f);
            lpRing.assign ((size_t) size, 0.0f);
            dbl.assign ((size_t) size, 0.0f); dw = 0; dTone[0] = dTone[1] = 0.0f;
            lfo[0] = 0.0; lfo[1] = 2.1;
            lfoInc[0] = MathConstants<double>::twoPi * 0.61 / sr; lfoInc[1] = MathConstants<double>::twoPi * 0.47 / sr;
            w = 0;

            dec = jmax (1, (int) std::floor (sr / 8000.0));
            fsD = sr / dec;
            const int tauMaxAll = (int) std::ceil (fsD / 50.0) + 2;
            int dsz = 1; while (dsz < 3 * tauMaxAll + 8) dsz <<= 1;
            dRing.assign ((size_t) dsz, 0.0f); dMask = dsz - 1; dW = 0; decCount = 0;
            yinBuf.assign ((size_t) (3 * tauMaxAll + 8), 0.0f);
            diff.assign ((size_t) (tauMaxAll + 2), 0.0);
            // passa-basso del rilevatore: Butterworth 4 poli a 1,5 kHz (toglie le formanti alte e protegge la decimazione)
            lpA.setLowPass (sr, 1500.0, 0.5412); lpB.setLowPass (sr, 1500.0, 1.3066);
            lpA.reset(); lpB.reset();
            hop = jmax (16, (int) std::round (0.00133 * sr)); hopCount = 0;

            latency.update();
            centre = latency.get();
            dA = dB = (double) centre; fadePos = -1; drift = false; inLevel = 0.0f; spliceWait = 0; voiceRef = inRef = 0.0; patternMul = 1;
            r = rTarget = 1.0; rStep = 0.0;
            period = 0.0; voiced = false; unvoicedTime = 1.0;
            corr = over = 0.0; curTarget = -1; heldTime = 0.0;
            for (auto& h : hist) h = 0.0; histN = 0; jumpCount = 0; rawPrev = 0.0;
            wasVoiced = false; pendingTarget = -1; pendingTime = edgeTime = 0.0; noteLP = lastNote = 0.0;
            for (auto* q : { gainRamp, mixRamp, widRamp }) { q[0].reset(); q[1].reset(); }
            meterA = -1.0f; meterB = 0.0f; meterC = -1.0f;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0 || mask == 0) return;
            const int np = nc == 1 ? 1 : 2;
            // la latenza dichiarata la aggiorna il thread dei messaggi: qui si segue solo quella gia' pubblicata
            if (latency.get() != centreFor (range->getIndex())) latency.requestUpdate();
            const int c0 = latency.get();
            if (c0 != centre) { centre = c0; if (fadePos < 0) startFade (dA, (double) centre, 0.005 * sampleRate); }
            ScopedNoDenormals noDenormals;
            const float outTarget = (float) fromDb (outGain->get());
            const float mixT = dblMix->get() * 0.01f, widT = dblWidth->get() * 0.01f;
            const float kRamp = (float) coef (5.0, sampleRate);   // due poli da 5 ms: partenza e arrivo senza spigoli

            for (int i = 0; i < n; ++i)
            {
                float x[2];
                for (int c = 0; c < 2; ++c) { x[c] = b.getSample (jmin (c, nc - 1), i); if (! std::isfinite (x[c])) x[c] = 0.0f; }
                const int wi = (int) (w & mask);
                buf[0][(size_t) wi] = x[0]; buf[1][(size_t) wi] = x[1];
                const float m = np == 1 ? x[0] : 0.5f * (x[0] + x[1]);
                mono[(size_t) wi] = m;
                float lp = (float) lpB.process (lpA.process (m));
                if (! std::isfinite (lp)) { lpA.reset(); lpB.reset(); lp = 0.0f; }   // un valore non valido non blocca il rilevatore
                lpRing[(size_t) wi] = lp;
                if (++decCount >= dec) { decCount = 0; dRing[(size_t) (dW & dMask)] = lp; ++dW; }
                ++w;
                if (++hopCount >= hop) { hopCount = 0; analyse(); }

                // rapporto d'intonazione: rampa lineare tra due analisi (niente gradini)
                if (rStep != 0.0)
                {
                    r += rStep;
                    if ((rStep > 0.0 && r >= rTarget) || (rStep < 0.0 && r <= rTarget)) { r = rTarget; rStep = 0.0; }
                }

                if (fadePos < 0) maybeSplice();

                const float gainNow = gainRamp[1].next (gainRamp[0].next (outTarget, kRamp), kRamp);   // guadagno senza gradini
                const float dMix = mixRamp[1].next (mixRamp[0].next (mixT, kRamp), kRamp);
                const float dWid = widRamp[1].next (widRamp[0].next (widT, kRamp), kRamp);
                float y[2];
                for (int c = 0; c < np; ++c)
                {
                    float v = read (c, dA);
                    if (fadePos >= 0)
                    {
                        const float t = (float) fadePos / (float) fadeLen;
                        const float g = 0.5f - 0.5f * std::cos (MathConstants<float>::pi * t);
                        v = v * (1.0f - g) + read (c, dB) * g;
                    }
                    y[c] = v * gainNow;
                }
                if (np == 1) y[1] = y[0];
                // la voce entra sempre nella memoria del doubler: accendendolo le copie ci sono gia', senza attacco secco
                dbl[(size_t) (dw & mask)] = np == 1 ? y[0] : 0.5f * (y[0] + y[1]); ++dw;
                if (dMix > 0.0f) doubler (y, np, dMix, dWid);
                // mai piu' vicino di 3 campioni alla scrittura (la lettura cubica guarda 2 campioni avanti)
                dA = jmax (3.0, dA + 1.0 - r);
                if (drift && fadePos < 0) dA += jlimit (-0.02, 0.02, (double) centre - dA);   // +-2 %: inudibile, niente salti
                inLevel += 0.002f * (m * m - inLevel);
                if (! std::isfinite (inLevel)) inLevel = 0.0f;
                if (fadePos >= 0)
                {
                    dB = jmax (3.0, dB + 1.0 - r);
                    if (++fadePos >= fadeLen) { dA = dB; fadePos = -1; }
                }
                for (int c = 0; c < nc; ++c) b.setSample (c, i, y[c]);
            }
            for (int c = 2; c < b.getNumChannels(); ++c) b.clear (c, 0, n);
        }

        /** Doubler: due copie della voce corretta, ritardate di 15 e 23 ms con un ritardo che oscilla piano (circa
            +-10 cent, come due riprese cantate), aperte a sinistra e destra secondo l'ampiezza. Nessuna latenza in piu'. */
        void doubler (float* y, int np, float mix, float width)
        {
            float v[2];
            for (int k = 0; k < 2; ++k)
            {
                lfo[k] += lfoInc[k]; if (lfo[k] > MathConstants<double>::twoPi) lfo[k] -= MathConstants<double>::twoPi;
                const double d = (k == 0 ? 0.015 : 0.023) * sampleRate + 0.0016 * sampleRate * std::sin (lfo[k]);
                const double pos = (double) (dw - 1) - d;
                const int64 i0 = (int64) std::floor (pos);
                const float f = (float) (pos - (double) i0);
                const float a = dbl[(size_t) (i0 & mask)], b = dbl[(size_t) ((i0 + 1) & mask)];
                float s = a + (b - a) * f;
                // timbro leggermente diverso per ogni copia
                dTone[k] += (k == 0 ? 0.55f : 0.35f) * (s - dTone[k]);
                if (! std::isfinite (dTone[k])) dTone[k] = 0.0f;
                v[k] = dTone[k];
            }
            const float dry = 1.0f - 0.35f * mix, wet = 0.7f * mix;
            if (np == 1) { y[0] = y[0] * dry + wet * 0.5f * (v[0] + v[1]); return; }
            const float pl = 0.5f + 0.5f * width, pr = 0.5f - 0.5f * width;   // copia 0 a sinistra, copia 1 a destra
            const float l = v[0] * pl + v[1] * pr, rr = v[0] * pr + v[1] * pl;
            y[0] = y[0] * dry + wet * l;
            y[1] = y[1] * dry + wet * rr;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterChoice *key = nullptr, *scale = nullptr, *range = nullptr, *stabilizer = nullptr;
        AudioParameterFloat *speed = nullptr, *sustain = nullptr, *tolerance = nullptr,
                            *amount = nullptr, *refA = nullptr, *outGain = nullptr, *dblMix = nullptr, *dblWidth = nullptr;
        std::array<AudioParameterBool*, 12> notes {};

        // per i test: intonazione rilevata (Hz, 0 = nessuna) e correzione attuale (semitoni)
        double detectedHz() const { return voiced && period > 0.0 ? sampleRate / period : 0.0; }
        double currentCorrection() const { return corr + over; }

    private:
        struct Biquad
        {
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            void setLowPass (double sr, double f, double q)
            {
                const double w0 = MathConstants<double>::twoPi * f / sr, al = std::sin (w0) / (2.0 * q), cw = std::cos (w0), a0 = 1.0 + al;
                b0 = (1.0 - cw) * 0.5 / a0; b1 = (1.0 - cw) / a0; b2 = b0; a1 = -2.0 * cw / a0; a2 = (1.0 - al) / a0;
            }
            void reset() { z1 = z2 = 0.0; }
            double process (double x)
            {
                const double y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };

        LatencyFollower latency { *this, [this] { return centreFor (range->getIndex()); }, 0 };

        double sampleRate = 48000.0, fsD = 8000.0;
        std::array<std::vector<float>, 2> buf;
        std::vector<float> mono, lpRing, dRing, yinBuf;
        std::vector<double> diff;
        int64 w = 0, dW = 0;
        int mask = 0, dMask = 0, dec = 6, decCount = 0, hop = 120, hopCount = 0;
        Biquad lpA, lpB;

        int centre = 0;
        double dA = 0.0, dB = 0.0;
        int fadePos = -1, fadeLen = 1, spliceWait = 0, patternMul = 1;
        double patternDiff = 0.0;
        double r = 1.0, rTarget = 1.0, rStep = 0.0;

        double period = 0.0;        // periodo della voce (campioni a piena frequenza), 0 = sconosciuto
        bool voiced = false;
        double unvoicedTime = 1.0;
        double corr = 0.0, over = 0.0, heldTime = 0.0, pendingTime = 0.0, edgeTime = 0.0, noteLP = 0.0, lastNote = 0.0;
        bool wasVoiced = false;
    public:
        static inline bool resetOnChange = true;   // solo per i test di confronto
        static inline std::FILE* debugLog = nullptr; // solo per i test (--test-render con BQ_PCLOG)
        void dbg (const char* what, double a = 0, double b = 0, double c = 0, double d = 0)
        { if (debugLog != nullptr) std::fprintf (debugLog, "%.4f %s %.2f %.2f %.3f %.2f\n", (double) w / sampleRate, what, a, b, c, d); }
    private:
        int curTarget = -1, pendingTarget = -1;
        double hist[2] {}; int histN = 0; int jumpCount = 0; double rawPrev = 0.0;
        GainRamp gainRamp[2], mixRamp[2], widRamp[2];
        float inLevel = 0.0f;   // potenza media dell'ingresso (~10 ms)
        double voiceRef = 0.0, inRef = 0.0;   // massimi recenti (decadono in ~4 s): soglie relative al livello della voce
        bool drift = false;     // senza voce: la testina rientra al centro scorrendo, senza sfumature
        std::vector<float> dbl; int64 dw = 0; double lfo[2] {}, lfoInc[2] {}; float dTone[2] {};

    public:   // usata anche da Voce profonda
        static constexpr int sincHalf = 8, sincPhases = 256;
        /** Coefficienti della lettura: per ogni frazione di campione 16 pesi (finestra di Kaiser), somma 1. */
        static const std::vector<float>& sincTable()
        {
            static const std::vector<float> table = []
            {
                std::vector<float> t ((size_t) ((sincPhases + 1) * 2 * sincHalf));
                auto i0 = [] (double x) { double a = 1.0, y = 1.0; for (int k = 1; k < 30; ++k) { a *= (x * 0.5 / k) * (x * 0.5 / k); y += a; } return y; };
                const double beta = 6.0;
                for (int p = 0; p <= sincPhases; ++p)
                {
                    double sum = 0.0, h[2 * sincHalf];
                    for (int k = 0; k < 2 * sincHalf; ++k)
                    {
                        const double x = (double) (k - sincHalf + 1) - (double) p / sincPhases, u = x / sincHalf;
                        const double sn = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (MathConstants<double>::pi * x) / (MathConstants<double>::pi * x);
                        h[k] = std::abs (u) >= 1.0 ? 0.0 : sn * i0 (beta * std::sqrt (1.0 - u * u)) / i0 (beta);
                        sum += h[k];
                    }
                    for (int k = 0; k < 2 * sincHalf; ++k) t[(size_t) (p * 2 * sincHalf + k)] = (float) (h[k] / sum);
                }
                return t;
            }();
            return table;
        }
    private:

        /** Campione di "d" campioni fa (d = 0: quello appena scritto; w e' gia' avanzato). */
        inline float read (int c, double d) const
        {
            const double pos = (double) (w - 1) - d;
            const int64 i = (int64) std::floor (pos);
            const float f = (float) (pos - (double) i);
            const float* s = buf[(size_t) c].data();
            // lettura a 16 punti (seno cardinale finestrato): acuti intatti. La cubica li smorzava (-1,6 dB a 16 kHz) e
            // aggiungeva sporco sopra i 10 kHz. Servono 8 campioni avanti: vicinissimo alla scrittura resta la cubica
            if (d >= (double) sincHalf)
            {
                const auto& t = sincTable();
                const float ph = f * (float) sincPhases;
                const int p = jmin (sincPhases - 1, (int) ph);
                const float g = ph - (float) p;
                const float *h0 = t.data() + p * 2 * sincHalf, *h1 = h0 + 2 * sincHalf;
                float y = 0.0f;
                for (int k = 0; k < 2 * sincHalf; ++k) y += s[(i - sincHalf + 1 + k) & mask] * (h0[k] + g * (h1[k] - h0[k]));
                return y;
            }
            const float xm1 = s[(i - 1) & mask], x0 = s[i & mask], x1 = s[(i + 1) & mask], x2 = s[(i + 2) & mask];
            const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0;
        }

        void startFade (double from, double to, double len)
        {
            dA = from; dB = to;
            fadeLen = jmax (16, (int) std::round (len));
            fadePos = 0;
        }

        /** Quando la testina si allontana dal centro di mezzo periodo, salta di un periodo dove il segnale combacia. */
        void maybeSplice()
        {
            drift = false;
            const double c = (double) centre;
            const double tMax = tMaxForCentre();
            if (period > 0.0 && period <= tMax && unvoicedTime < 0.03)
            {
                // voce graffiata con cicli alterni (il disegno si ripete ogni 2 periodi): le giunte saltano 2 periodi,
                // cosi' l'alternanza resta intatta. Saltarne uno solo la spezzava a ogni giunta (il gracchio)
                const double T = (patternMul == 2 && 2.0 * period <= tMax) ? 2.0 * period : period;
                // centro cambiato (gamma della voce): un solo passaggio sfumato, niente giunte in serie
                // (o periodo cambiato di colpo, es. un'ottava): si salta di un numero intero di periodi verso il centro,
                // nel punto dove il segnale combacia; una sfumatura tra due punti qualsiasi gracchierebbe
                // attesa dopo un punto di giunta poco simile (vedi splice): si riprova poco piu' avanti
                if (spliceWait > 0) { --spliceWait; return; }
                if (std::abs (dA - c) > 1.5 * T + upShift (T))
                {
                    const int k = (int) std::round (std::abs (dA - c) / T);
                    if (k >= 1 && k <= 8) { dbg ("centro-k", dA, c, T, k); splice (dA > c ? -1 : +1, T, k); return; }
                    dbg ("centro", dA, c, T); startFade (dA, c, fadeMaxFor (sampleRate)); return;
                }
                // correzioni ampie verso l'alto: la testina scende in fretta, la giunta parte prima cosi' durante la
                // sfumatura resta sempre lontana dalla scrittura
                if (dA < lowEdge (T)) { splice (+1, T); return; }
                // isteresi: una giunta verso l'alto atterra appena sopra c + T/2, quindi la soglia alta sta un quarto di
                // periodo piu' in la'. Senza, la testina rimbalzava avanti e indietro con giunte ogni 5 ms (il gracchio)
                if (dA > highEdge (T)) { splice (-1, T); return; }
            }
            else if (std::abs (dA - c) > 2.0 && unvoicedTime >= 0.03)
            {
                // senza voce (consonanti, silenzio): si torna al centro con una sfumatura, nessun periodo da rispettare
                // nel silenzio vero una sfumatura breve; su consonanti e voce sporca nessuna giunta (due punti qualsiasi
                // sfumati tra loro gracchiano): la testina torna al centro scorrendo appena piu' veloce o piu' lenta
                // silenzio vero: 50 dB sotto il livello recente (mai oltre -50 dBFS), non un calo dentro la frase
                if (inLevel < jlimit (1.0e-10, 1.0e-5, inRef * 1.0e-5)) { dbg ("senzavoce", dA, c); startFade (dA, c, 0.005 * sampleRate); return; }
                drift = true;
                return;
            }
            // sicurezza: mai troppo vicino alla scrittura ne' oltre il tratto previsto
            if (dA < 4.0 || dA > c + 1.2 * tMax + upShift (tMax)) { dbg ("sicurezza", dA, c, period); startFade (dA, c, 0.003 * sampleRate); }
        }

        /** Durata desiderata di una giunta: un periodo (1,5-6 ms), piu' corta solo per spostamenti molto ampi verso l'alto. */
        double fadeFor (double T) const
        {
            double len = jlimit (0.0015 * sampleRate, fadeMaxFor (sampleRate), T);
            if (rTarget > 1.0) len = jmin (len, jmax (0.0015 * sampleRate, 0.9 * T / (rTarget - 1.0)));
            return len;
        }
        /** Somiglianza normalizzata tra l'ultimo tratto dell'ingresso e quello L campioni prima. */
        double similarityAt (int L, int win) const
        {
            const int stride = jmax (1, (int) std::round (sampleRate / 24000.0));
            double xy = 0.0, ea = 1.0e-12, eb = 1.0e-12;
            for (int k = 0; k < win; k += stride)
            {
                const float a = mono[(size_t) ((w - 1 - k) & mask)], b = mono[(size_t) ((w - 1 - k - L) & mask)];
                xy += (double) a * b; ea += (double) a * a; eb += (double) b * b;
            }
            return xy / std::sqrt (ea * eb);
        }
        /** Cicli alterni: il segnale combacia molto meglio dopo 2 periodi che dopo 1 (voce graffiata, raddoppio del periodo). */
        void updatePattern()
        {
            const int T = (int) std::round (period);
            if (T < 8 || 4 * T + 8 > mask) { patternMul = 1; return; }
            const int win = jmin (4 * T, (int) (0.012 * sampleRate));
            const double s1 = similarityAt (T, win), s2 = similarityAt (2 * T, win);
            // media su ~25 ms e isteresi larga: niente cambi continui tra 1 e 2 (ogni cambio sposta le soglie)
            patternDiff += 0.05 * ((s2 - s1) - patternDiff);
            if (patternMul == 1 && patternDiff > 0.03 && s2 > 0.6) patternMul = 2;
            else if (patternMul == 2 && patternDiff < -0.01) patternMul = 1;
        }

        /** Soglie della testina: sotto lowEdge si salta indietro di un periodo, sopra highEdge in avanti. */
        double lowEdge (double T) const { return jmax ((double) centre - 0.5 * T, 4.0 + upShift (T)); }
        double highEdge (double T) const { return jmax ((double) centre + 0.75 * T, lowEdge (T) + 1.3 * T); }
        /** Di quanto scende la testina durante una giunta (0 per spostamenti verso il basso). */
        double upShift (double T) const { return jmax (0.0, jmax (r, rTarget) - 1.0) * fadeFor (T); }

        void splice (int dir, double T, int periods = 1)
        {
            const double c = (double) centre;
            int lMin = (int) std::floor ((periods - 0.1) * T), lMax = (int) std::ceil ((periods + 0.1) * T);
            // limiti: la nuova testina resta tra 4 campioni e il tratto previsto
            if (dir < 0) lMax = jmin (lMax, (int) std::floor (dA - 4.0));
            else         lMax = jmin (lMax, (int) std::floor (c + 1.2 * tMaxForCentre() + upShift (T) - dA));
            // l'arrivo resta dentro le soglie con un margine: nessuna giunta subito dopo nel verso opposto
            const int lLand = dir < 0 ? (int) std::floor (dA - lowEdge (T) - 0.1 * T) : (int) std::floor (highEdge (T) - 0.1 * T - dA);
            if (periods == 1 && lLand >= (int) std::floor (0.8 * T)) lMax = jmin (lMax, lLand);
            lMin = jmax (2, jmin (lMin, lMax));
            if (lMax < 2) { dbg ("nolmax", dA, c, T); startFade (dA, c, 0.003 * sampleRate); return; }

            // confronto sul periodo appena letto (all'indietro: nessun campione futuro, nessuna latenza in piu')
            const int win = jlimit (32, (int) fadeMaxFor (sampleRate), (int) std::round (T));
            const int stride = jmax (1, (int) std::round (sampleRate / 24000.0));
            const int64 pA = (int64) std::floor ((double) (w - 1) - dA);
            auto score = [&] (int L)
            {
                const int64 pB = pA - (int64) dir * L;
                double xy = 0.0, ea = 1.0e-12, eb = 1.0e-12;
                for (int k = 0; k < win; k += stride)
                {
                    const float a = mono[(size_t) ((pA - k) & mask)], bb = mono[(size_t) ((pB - k) & mask)];
                    xy += (double) a * bb; ea += (double) a * a; eb += (double) bb * bb;
                }
                return xy / std::sqrt (ea * eb);
            };
            const double Tk = periods * T;
            int best = jlimit (lMin, lMax, (int) std::round (Tk));
            double bestS = -2.0;
            for (int L = lMin; L <= lMax; L += stride)
            {
                // a parita' di somiglianza si preferisce il periodo rilevato
                const double s = score (L) - 0.05 * std::abs (L - Tk) / T;
                if (s > bestS) { bestS = s; best = L; }
            }
            if (stride > 1)
                for (int L = jmax (lMin, best - stride + 1); L <= jmin (lMax, best + stride - 1); ++L)
                {
                    const double s = score (L) - 0.05 * std::abs (L - Tk) / T;
                    if (s > bestS) { bestS = s; best = L; }
                }
            double frac = 0.0;
            if (best - 1 >= lMin && best + 1 <= lMax)
            {
                const double sm = score (best - 1), s0 = score (best), sp = score (best + 1), den = sm - 2.0 * s0 + sp;
                if (den < -1.0e-9) frac = jlimit (-0.5, 0.5, 0.5 * (sm - sp) / den);
            }
            const double L = (double) best + frac;
            // durata della giunta: un periodo (1,5-6 ms), mai tanto da portare una testina a meno di 4 campioni
            double len = fadeFor (T);
            if (r > 1.0) len = jmin (len, (jmin (dA, dA + dir * L) - 4.0) / (r - 1.0));
            // punto poco simile (cambio di nota, voce graffiata, fine parola): la giunta si sentirebbe. Si aspetta un punto
            // che combacia finche' la testina ha spazio vero (non solo fino alla soglia): sulle note medie e acute sono
            // diversi periodi, e la latenza non cambia. Solo a spazio finito si sfuma comunque
            if (bestS < 0.9)
            {
                const bool room = dir < 0 ? dA < c + 1.1 * tMaxForCentre()
                                          : dA > 8.0 + upShift (T) + 0.25 * T;
                if (room) { spliceWait = jmax (8, (int) (0.12 * T)); dbg ("attesa", L, T, bestS); return; }
            }
            if (bestS < 0.4) len = jmax (len, fadeMaxFor (sampleRate));
            dbg (dir > 0 ? "giunta+" : "giunta-", L, T, bestS, len);
            startFade (dA, dA + dir * L, jmax (16.0, len));
        }

        /** Ogni 1,33 ms: intonazione (YIN) e correzione. */
        void analyse()
        {
            const double fMin = minFreq (range->getIndex());
            const int tauMax = jmin ((int) diff.size() - 2, (int) std::ceil (fsD / fMin));
            const int tauMin = jmax (2, (int) std::floor (fsD / 1100.0));
            // finestra di confronto: 2 periodi della voce gia' trovata (piu' corta = piu' pronta), un periodo massimo se no
            const int W = voiced && period > 0.0 ? jlimit (2 * tauMin, tauMax, (int) std::ceil (2.0 * period / dec)) : tauMax;
            const int N = W + tauMax;
            const double dt = (double) hop / sampleRate;
            if (dW < N) { noVoice (dt); return; }
            double energy = 0.0;
            for (int k = 0; k < N; ++k)
            {
                const float v = dRing[(size_t) ((dW - N + k) & dMask)];
                yinBuf[(size_t) k] = v;
                energy += (double) v * v;
            }
            // soglia di presenza relativa al livello recente della voce (45 dB sotto il suo massimo degli ultimi secondi),
            // mai oltre -55 dBFS e mai sotto -85: con un microfono a livello basso (prima di compressori che alzano
            // tutto) la voce veniva persa a meta' frase e la correzione si accendeva e spegneva di continuo
            const double eNow = energy / N;
            const double fall = std::exp (-dt / 4.0);
            voiceRef = jmax (eNow, voiceRef * fall);
            inRef = jmax ((double) inLevel, inRef * fall);
            if (eNow < jlimit (3.2e-9, 3.2e-6, voiceRef * 3.2e-5)) { noVoice (dt); return; }

            const float* x = yinBuf.data();
            double run = 0.0;
            int found = -1;
            double bestV = 1.0e30; int bestT = -1;
            diff[0] = 1.0;
            for (int tau = 1; tau <= tauMax; ++tau)
            {
                double d = 0.0;
                // si confrontano gli ultimi W campioni con quelli tau prima: l'analisi riguarda la voce piu' recente
                for (int j = N - W; j < N; ++j) { const double e = (double) x[j] - (double) x[j - tau]; d += e * e; }
                run += d;
                diff[(size_t) tau] = run > 0.0 ? d * tau / run : 1.0;
            }
            for (int tau = tauMin; tau <= tauMax; ++tau)
            {
                const double v = diff[(size_t) tau];
                if (v < bestV) { bestV = v; bestT = tau; }
                if (found < 0 && v < 0.12)
                {
                    while (tau + 1 <= tauMax && diff[(size_t) tau + 1] < diff[(size_t) tau]) ++tau;
                    found = tau;
                    break;
                }
            }
            if (found < 0)
            {
                // voce graffiata/ruvida: periodicita' piu' debole ma ancora vicina al periodo appena seguito.
                // Si continua a seguirla invece di spegnere e riaccendere la correzione (era il gracchio sulle note sporche)
                const bool rough = bestT > 0 && bestV <= 0.45 && period > 0.0 && unvoicedTime < 0.06
                                   && std::abs (std::log2 (bestT * dec / period)) < 1.5 / 12.0;
                if (bestT < 0 || (bestV > 0.22 && ! rough)) { noVoice (dt); return; }
                found = bestT;
            }
            double tauF = (double) found;
            if (found > tauMin && found < tauMax)
            {
                const double a = diff[(size_t) found - 1], c = diff[(size_t) found], e = diff[(size_t) found + 1], den = a - 2.0 * c + e;
                if (den > 1.0e-12) tauF += jlimit (-0.5, 0.5, 0.5 * (a - e) / den);
            }
            double T = refine (tauF * dec, W * dec);
            if (T <= 0.0) { noVoice (dt); return; }
            T = fixOctave (T);

            // un salto oltre 0,7 semitoni dal valore accettato vale solo se confermato da 3 analisi di fila coerenti
            // (4 ms): errori d'ottava o di periodo isolati non passano, i cambi di nota veri si'
            const double lg = std::log2 (T);
            double use = lg;
            if (histN >= 1 && std::abs (lg - hist[1]) > 0.7 / 12.0)
            {
                jumpCount = (jumpCount > 0 && std::abs (lg - rawPrev) < 0.3 / 12.0) ? jumpCount + 1 : 1;
                if (jumpCount < 3) use = hist[1];
                else jumpCount = 0;
            }
            else jumpCount = 0;
            rawPrev = lg;
            hist[0] = hist[1]; hist[1] = use; histN = jmin (2, histN + 1);
            period = std::exp2 (use);
            updatePattern();
            voiced = true;
            unvoicedTime = 0.0;
            control (sampleRate / period, dt);
        }

        /** Ottava giusta: il rilevatore lavora sotto 1,5 kHz e puo' prendere meta' periodo (seconda armonica forte) o il doppio
            (voce graffiata). Si confrontano i tre periodi sul segnale intero, con un vantaggio per quello gia' seguito. */
        double fixOctave (double T) const
        {
            const double tLo = sampleRate / 1100.0, tHi = sampleRate / minFreq (range->getIndex());
            const bool known = period > 0.0 && unvoicedTime < 0.05;
            double best = T, bestS = -10.0;
            for (double m : { 1.0, 0.5, 2.0 })
            {
                const double t = T * m;
                if (t < tLo || t > tHi) continue;
                const int win = jlimit (64, (int) (0.02 * sampleRate), (int) (2.0 * jmax (T, t)));
                double s = similarityAt ((int) std::round (t), win);
                if (known) { if (std::abs (std::log2 (t / period)) < 0.12) s += 0.05; }
                if (m != 1.0) s -= 0.05;
                if (s > bestS) { bestS = s; best = t; }
            }
            return best;
        }

        /** Rifinitura del periodo a piena frequenza (differenza quadratica attorno alla stima, poi parabola). */
        double refine (double t0, int Wf)
        {
            const int c = (int) std::round (t0);
            const int st = jmax (1, dec / 4);
            // +-meta' del passo di decimazione (almeno 2 campioni): il minimo vero cade sempre dentro
            const int span = jlimit (2, 12, dec / 2 + 1);
            double v[25];
            for (int k = -span; k <= span; ++k)
            {
                const int L = c + k;
                if (L < 2) return t0;
                double d = 0.0;
                const int64 base = w - 1 - L - Wf;
                for (int j = 0; j < Wf; j += st)
                {
                    const double e = (double) lpRing[(size_t) ((base + j) & mask)] - (double) lpRing[(size_t) ((base + j + L) & mask)];
                    d += e * e;
                }
                v[k + span] = d;
            }
            int m = 0;
            for (int k = 1; k <= 2 * span; ++k) if (v[k] < v[m]) m = k;
            double t = (double) (c + m - span);
            if (m > 0 && m < 2 * span)
            {
                const double den = v[m - 1] - 2.0 * v[m] + v[m + 1];
                if (den > 1.0e-18) t += jlimit (-0.5, 0.5, 0.5 * (v[m - 1] - v[m + 1]) / den);
            }
            return t;
        }

        void noVoice (double dt)
        {
            voiced = false;
            wasVoiced = false;
            patternMul = 1; patternDiff = 0.0;   // senza voce
            unvoicedTime += dt;
            histN = 0;
            // senza voce la correzione si spegne dolcemente (nessun salto sulle consonanti)
            const double k = std::exp (-dt / 0.03);
            corr *= k; over *= k;
            if (unvoicedTime > 0.08) { curTarget = -1; heldTime = 0.0; }
            setRatio (corr + over);
            meterA = -1.0f; meterB = (float) ((corr + over) * 100.0); meterC = -1.0f;
        }

        void control (double f, double dt)
        {
            const double note = 69.0 + 12.0 * std::log2 (f / (double) refA->get());
            const int act = activeNotes();
            if (act == 0) { noVoice (dt); meterA = (float) note; meterC = -1.0f; return; }   // nessuna nota attiva: nessuna correzione
            auto allowed = [&] (int nt) { return ((act >> ((nt % 12 + 12) % 12)) & 1) != 0; };
            // stessa nota un'ottava sopra o sotto (voce graffiata, armonica forte): la classe non cambia, quindi la nota
            // agganciata si sposta con lei e la correzione prosegue. Ripartire da zero faceva uno scatto a ogni salto
            if (curTarget >= 0)
            {
                const double oct = 12.0 * std::round ((note - lastNote) / 12.0);
                if (oct != 0.0 && std::abs (note - lastNote - oct) < 1.0)
                {
                    curTarget += (int) oct; noteLP += oct; lastNote += oct;
                    if (pendingTarget >= 0) pendingTarget += (int) oct;
                }
            }
            // nota della scala piu' vicina (il cambio cade a meta' strada tra due note, come nei tuner commerciali)
            int cand = (int) std::round (note);
            for (int d = 0; d <= 6; ++d)
            {
                const int lo = (int) std::floor (note) - d, hi = (int) std::ceil (note) + d;
                const bool al = allowed (lo), ah = allowed (hi);
                if (al || ah) { cand = al && ah ? (note - lo <= hi - note ? lo : hi) : al ? lo : hi; break; }
            }
            // note stabilizer: una nota nuova deve restare per un po' (e un po' oltre la meta') prima di essere presa:
            // niente sfarfallio quando la voce oscilla sul confine tra due note
            static const double holdS[] = { 0.0, 0.03, 0.06, 0.10 }, marginS[] = { 0.0, 0.10, 0.20, 0.30 };
            const int stab = stabilizer->getIndex();
            int target = cand;
            bool waiting = false;   // nota nuova in attesa di conferma
            if (cand == curTarget) edgeTime = 0.0;
            if (curTarget >= 0 && cand != curTarget && allowed (curTarget) && stab == 0)
            {
                // anche senza stabilizer: la nota nuova e' presa subito se la voce passa il confine di 0,25 semitoni.
                // Appena oltre il confine si resta sulla vecchia (la correzione rimbalzava tra le due note ogni pochi ms),
                // ma non per sempre: dopo 150 ms di fila vale la nuova
                edgeTime += dt;
                if (std::abs (note - curTarget) - std::abs (note - cand) < 0.5 && edgeTime < 0.15) target = curTarget;
                else edgeTime = 0.0;
            }
            else if (curTarget >= 0 && cand != curTarget && allowed (curTarget) && stab > 0)
            {
                // la nuova nota vale solo se la voce va oltre la meta' di "margine" e ci resta per "hold"
                const bool clear = std::abs (note - curTarget) - std::abs (note - cand) >= 2.0 * marginS[stab];
                if (clear && cand == pendingTarget) pendingTime += dt;
                else if (clear) { pendingTarget = cand; pendingTime = 0.0; }
                else { pendingTarget = -1; pendingTime = 0.0; }
                if (! clear || pendingTime < holdS[stab]) { target = curTarget; waiting = clear; }
            }
            const bool confirmed = target != curTarget && pendingTime > 0.0;   // cambio dopo l'attesa dello stabilizer
            const double s = speed->get();
            if (target != curTarget)
            {
                // retune speed negativa: cambio istantaneo con un piccolo scatto oltre la nota (-3 ms = 12% del salto)
                if (s < 0.0 && curTarget >= 0) over += (-s / 3.0) * 0.12 * (double) (target - curTarget);
                // la media segue il salto di nota: l'uscita resta continua anche quando il vibrato tocca il confine
                if (curTarget >= 0) noteLP += (double) (target - curTarget);
                // cambio di nota: la correzione riparte da zero (come MetaTune e Auto-Tune), la voce parte da dove e'
                // e raggiunge la nota nuova con la retune speed
                // (solo sui salti veri; in un glissando continuo la correzione resta continua)
                if (curTarget >= 0 && resetOnChange && wasVoiced && (std::abs (note - lastNote) > 0.7 || confirmed)) corr = 0.0;
                curTarget = target;
                heldTime = 0.0; pendingTarget = -1; pendingTime = 0.0;
            }
            else heldTime += dt;
            if (! wasVoiced) noteLP = note;
            wasVoiced = true;
            lastNote = note;

            // sustain negativo: si corregge l'intonazione media della nota (passa-basso), le oscillazioni piu' rapide
            // (vibrato naturale) restano. -50 = circa 19 ms, -100 = circa 68 ms
            const double susV = sustain->get();
            const double tauS = susV < 0.0 ? 0.068 * std::pow (-susV / 100.0, 1.85) : 0.0;
            noteLP = tauS > 0.0 ? note + std::exp (-dt / tauS) * (noteLP - note) : note;

            double want = (double) target - noteLP;
            const double tol = tolerance->get() * 0.01;
            if (std::abs (want) <= tol) want = 0.0;
            want *= amount->get() * 0.01;

            // retune speed = costante di tempo della correzione (0 o negativa = istantanea);
            // sustain positivo = correzione piu' rapida e piatta (+100: circa un sesto del tempo)
            double tau = s > 0.0 ? s * 0.001 : 0.0;
            if (susV > 0.0) tau *= 1.0 - 0.83 * (susV / 100.0) * (susV / 100.0);
            // in attesa di conferma la correzione resta ferma: niente trascinamento verso la nota vecchia
            if (! waiting) corr = tau > 0.0 ? want + std::exp (-dt / tau) * (corr - want) : want;
            over *= std::exp (-dt / 0.008);
            setRatio (corr + over);
            meterA = (float) note; meterB = (float) ((corr + over) * 100.0); meterC = (float) target;
        }

        void setRatio (double semis)
        {
            rTarget = std::exp2 (jlimit (-maxSemis, maxSemis, semis) / 12.0);
            rStep = (rTarget - r) / (double) hop;
            if (std::abs (rStep) < 1.0e-15) { r = rTarget; rStep = 0.0; }
        }
    };
}
