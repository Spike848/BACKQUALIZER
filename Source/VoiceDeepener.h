#pragma once
// Voce profonda: abbassa l'intonazione (con le formanti, come un nastro piu' lento), rinforza i bassi e alza le parti
// piano della voce. Comportamento ricavato dalle misure di un voice deepener commerciale, con latenza molto piu' bassa:
// lo spostamento di intonazione e' fatto nel tempo (due testine su una linea di ritardo, giunte scelte dove il segnale
// combacia) invece che con una FFT lunga. Incluso da AuditionEffects.h.

namespace AuditionFx
{
    class VoiceDeepener : public EffectBase
    {
    public:
        explicit VoiceDeepener (const Info& i) : EffectBase (i)
        {
            amount  = addFloat ("amount", juce::String (u8"Intensit\u00e0"), 0.0f, 100.0f, 50.0f, "%", 0);
            mode    = addChoice ("mode", juce::String (u8"Modalit\u00e0"), { "Normale", juce::String (u8"Incisiva (pi\u00f9 bassi e pi\u00f9 presenza)") }, 0);
            outGain = addFloat ("gain", "Guadagno di output", -24.0f, 24.0f, 0.0f, "dB", 1);
        }

        // --- costanti del ritardo variabile (a 48 kHz, scalate con la frequenza) ---
        // dMinMs: margine minimo delle testine oltre l'anticipo (preDelay, 5 ms) che gia' copre la finestra
        // di correlazione delle giunte (5 ms in avanti): 0,5 ms basta, latenza 3,5 ms piu' bassa
        double dMinMs = 0.5, jumpMinMs = 2.5, jumpMaxMs = 12.5, fadeMs = 5.0;   // modificabili solo dai test (prima di prepareToPlay)

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            for (auto& b : buf) std::fill (std::begin (b), std::end (b), 0.0f);
            w = 0;
            dMin = dMinMs * sr / 1000.0;
            jumpMin = jumpMinMs * sr / 1000.0;
            jumpMax = jumpMaxMs * sr / 1000.0;
            fadeLen = jmax (16, (int) (fadeMs * sr / 1000.0));
            // salti fino a 17 ms (voci fino a 60 Hz): con 12,5 ms le voci sotto 80 Hz non trovavano mai un ciclo intero e
            // diventavano ruvide. Il ritardo cresce solo mentre serve: centro e latenza dichiarata non cambiano
            jumpLong = jmax (jumpMax, 0.017 * sr);
            dTrigger = dMin + jumpLong;
            dCentre = dMin + 0.5 * jumpMax;
            lastJump = 0.006 * sr; spliceWait = 0;
            lookahead = jmax (1, (int) std::round (0.001 * sr));
            dA = dCentre; fadePos = -1;
            for (auto& e : env) e = 0.0;
            for (auto& g : gainDb) g = 0.0;
            limG = 1.0;
            detX1.set (sr, xLow); detX2.set (sr, xHigh); bandX1.set (sr, xLow); bandX2.set (sr, xHigh); bandAp.set (sr, xHigh);
            detX1.reset(); detX2.reset(); bandX1.reset(); bandX2.reset(); bandAp.reset();
            for (auto& s : lp) s.reset();
            aNow = -1.0f; outNow = -1.0f; lpMix = -1.0f;
            PitchCorrector::sincTable();   // calcolata qui, mai nel thread audio
            holdT.assign ((size_t) lookahead + 2, 0); holdV.assign ((size_t) lookahead + 2, 1.0f); holdHead = holdTail = 0;
            boxV.assign ((size_t) lookahead, 1.0f); boxSum = (double) lookahead; boxPos = 0; limT = 0;
            limRing = jmax (1, lookahead - 1);   // ritardo del limitatore: la rampa del guadagno finisce esattamente sul picco
            limDelay.assign ((size_t) 2 * (size_t) limRing, 0.0f);
            limW = 0;
            preDelay = std::round (preDelayMs * 0.001 * sr);
            lastAmount = -1.0f; lastMode = -1;
            // + 1 ms: ritardo di gruppo dei filtri di incrocio sulla voce (misurato sulle registrazioni)
            setLatencySamples ((int) std::round (latencyHeads() + preDelay + 0.001 * sr) + limRing);
        }

        /** Ritardo medio delle testine: costante (centro dell'oscillazione), qualunque sia il periodo della voce. */
        double latencyHeads() const { return dCentre; }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0) return;
            // in mono i due canali interni sono identici: si calcola il primo e si copia (stesso risultato)
            const int np = nc == 1 ? 1 : 2;
            // controlli sfumati: intensita' in ~30 ms, guadagno in ~8 ms, passa-basso acceso e spento in 10 ms
            const float aT = amount->get() * 0.01f;
            const int m = mode->getIndex();
            if (aNow < 0.0f) { aNow = aT; lpMix = aT > 0.0f ? 1.0f : 0.0f; }
            if (aNow != lastAmount || m != lastMode) updateCurves (aNow, m);
            double r = std::pow (2.0, -aNow / 12.0);   // 100% = un semitono sotto
            const float aStep = 1.0f - (float) std::exp (-16.0 / (0.030 * sampleRate)), mixStep = (float) (1.0 / (0.010 * sampleRate));
            // +0,25 dB a regime (pari al riferimento sulla voce vera), che sparisce verso 0%: a 0% l'effetto e' trasparente
            double trim = 0.25 * jmin (1.0, aNow * 4.0);
            const float outT = (float) fromDb (outGain->get()), kOut = (float) coef (8.0, sampleRate);
            if (outNow < 0.0f) outNow = outT;
            const double atk = std::exp (-1.0 / (atkMs * 0.001 * sampleRate)), rel = std::exp (-1.0 / (relMs * 0.001 * sampleRate));
            const double envC = std::exp (-1.0 / (envMs * 0.001 * sampleRate));
            const double limRel = std::exp (-1.0 / (0.050 * sampleRate));
            const float ceilLin = (float) fromDb (ceilingDb);
            float maxLimGr = 0.0f;

            for (int i = 0; i < n; ++i)
            {
                if (aNow != aT && --aWait <= 0)
                {
                    aWait = 16;
                    aNow += aStep * (aT - aNow);
                    if (std::abs (aT - aNow) < 0.0005f) aNow = aT;
                    updateCurves (aNow, m);
                    r = std::pow (2.0, -aNow / 12.0);
                    trim = 0.25 * jmin (1.0, aNow * 4.0);
                }
                outNow = std::abs (outNow - outT) < 1.0e-6f ? outT : outT + kOut * (outNow - outT);
                const float out = outNow;
                lpMix += jlimit (-mixStep, mixStep, (aNow > 0.0f ? 1.0f : 0.0f) - lpMix);
                float x[2];
                for (int c = 0; c < 2; ++c) x[c] = b.getSample (jmin (c, nc - 1), i);
                for (int c = 0; c < 2; ++c) buf[c][w & mask] = x[c];
                // rilevatore a 3 bande sull'ingresso: vede i cambi di livello prima che escano dalle testine
                {
                    double p[3] {};
                    for (int c = 0; c < np; ++c)
                    {
                        float lo, rest, mi, hi;
                        detX1.split (x[c], c, lo, rest);
                        detX2.split (rest, c, mi, hi);
                        p[0] += (double) lo * lo; p[1] += (double) mi * mi; p[2] += (double) hi * hi;
                    }
                    if (np == 1) for (auto& pk : p) pk *= 2.0;   // a + a == 2 * a, esatto
                    for (int k = 0; k < 3; ++k) env[k] = 0.5 * p[k] + envC * (env[k] - 0.5 * p[k]);
                }

                // 1) intonazione: testina che legge piu' lenta; quando il ritardo e' troppo, giunta su un punto che combacia
                float y[2];
                // giunta quando il ritardo supera il centro di mezzo periodo: cosi' oscilla sempre attorno allo stesso valore
                if (fadePos < 0 && r < 1.0 && dA >= jmax (dCentre + 0.5 * lastJump, dMin + lastJump + 0.0005 * sampleRate) && --spliceWait <= 0) startSplice();
                // intonazione invariata (0%): il ritardo torna al valore centrale dichiarato, con una sfumatura
                if (fadePos < 0 && r >= 1.0 && std::abs (dA - dCentre) > 0.5) { dFade = dCentre; fadeCorr = 1.0f; fadePos = 0; }
                for (int c = 0; c < np; ++c)
                {
                    float v = read (c, dA + preDelay);
                    if (fadePos >= 0)
                    {
                        const float t = (float) fadePos / (float) fadeLen;
                        const float g = 0.5f - 0.5f * std::cos (MathConstants<float>::pi * t);
                        // punti che combaciano poco ("s", soffi): volume tenuto pari, senza il buco a meta' dissolvenza
                        const float norm = 1.0f / std::sqrt (1.0f - 2.0f * g * (1.0f - g) * (1.0f - fadeCorr));
                        v = (v * (1.0f - g) + read (c, dFade + preDelay) * g) * norm;
                    }
                    y[c] = v;
                }
                if (np == 1) y[1] = y[0];
                if (fadePos >= 0 && ++fadePos >= fadeLen) { dA = dFade; fadePos = -1; }
                dA += 1.0 - r;
                if (fadePos >= 0) dFade += 1.0 - r;
                ++w;

                {
                    // 2) livellamento a 3 bande (crossover Linkwitz-Riley): ogni banda segue il proprio livello,
                    //    guadagno = K - s * livello (rapporto basso, senza soglia); la banda bassa ha piu' guadagno
                    float g[3];
                    for (int k = 0; k < 3; ++k)
                    {
                        const double lv = jmax (10.0 * std::log10 (env[k] + 1.0e-12), floorDb);
                        const double target = jlimit (-30.0, 48.0, kBand[k] - sBand[k] * lv);
                        const double coef = target < gainDb[k] ? atk : rel;
                        gainDb[k] = target + coef * (gainDb[k] - target);
                        g[k] = (float) fromDb (gainDb[k] + trim) * out;   // trim: pari al riferimento sulla voce vera
                    }
                    for (int c = 0; c < np; ++c)
                    {
                        float lo, rest, mi, hi;
                        bandX1.split (y[c], c, lo, rest);
                        bandX2.split (rest, c, mi, hi);
                        lo = bandAp.process (lo, c);   // stessa fase delle altre due bande
                        const float s = g[0] * lo + g[1] * mi + g[2] * hi, f = lp[c].process (s, 0);
                        y[c] = lpMix >= 1.0f ? f : s + lpMix * (f - s);
                    }
                    if (np == 1) y[1] = y[0];
                    // 3) limitatore d'uscita (look-ahead 1 ms)
                    const float pk = jmax (std::abs (y[0]), std::abs (y[1]));
                    const float req = pk > ceilLin ? ceilLin / pk : 1.0f;
                    const float gl = limiterGain (req, limRel);
                    maxLimGr = jmax (maxLimGr, 1.0f - gl);
                    for (int c = 0; c < np; ++c)
                    {
                        auto& d = limDelay[(size_t) (c * limRing + limW)];
                        const float delayed = d;
                        d = y[c];
                        y[c] = delayed * gl;
                    }
                    limW = (limW + 1) % limRing;
                }
                for (int c = 0; c < nc; ++c) b.setSample (c, i, y[c]);
            }
            meterA = (float) gainDb[1];             // guadagno della banda centrale (voce), dB
            meterB = maxLimGr;
            sanitizeStates();
        }

        /** Ritardo attuale del percorso audio in campioni (testine + anticipo + limitatore), per i test. */
        double currentDelay() const { return dA + preDelay + limRing; }
        double currentRatio() const { return std::pow (2.0, -amount->get() * 0.01 / 12.0); }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *amount, *outGain;
        AudioParameterChoice* mode;

        // curve (pubbliche per i test di confronto)
        static constexpr double xLow = 475.0, xHigh = 5000.0;
        double sBand[3] {}, kBand[3] {}, floorDb = -100.0, relMs = 18.0, atkMs = 8.0, envMs = 15.0, ceilingDb = -0.45, preDelayMs = 5.0;

        void updateCurves (float a, int m)
        {
            lastAmount = a; lastMode = m;
            // tabelle misurate per banda (intensita' 0, 25, 50, 75, 100%): pendenza s e costante K, guadagno = K - s * livello
            static const double xs[5] = { 0.0, 0.25, 0.5, 0.75, 1.0 };
            static const double sT[2][3][5] = { { { 0.0, 0.0366, 0.0796, 0.1219, 0.1663 }, { 0.0, 0.0383, 0.0735, 0.1086, 0.1436 }, { 0.0, 0.0278, 0.0606, 0.0904, 0.1183 } },
                  { { 0.0, 0.0934, 0.1937, 0.3042, 0.3911 }, { 0.0, 0.0852, 0.1675, 0.2488, 0.3366 }, { 0.0, 0.072, 0.1493, 0.2241, 0.2953 } } };
            static const double kT[2][3][5] = { { { 0.0, 0.697, 1.237, 1.802, 2.311 }, { 0.0, -0.864, -1.553, -2.17, -2.873 }, { 0.0, -0.545, -1.028, -1.479, -1.845 } },
                  { { 0.0, 1.442, 2.696, 3.363, 0.423 }, { 0.0, -1.708, -3.23, -4.592, -6.37 }, { 0.0, -1.246, -2.435, -3.635, -4.646 } } };
            auto interp = [&] (const double* t)
            {
                for (int k = 0; k < 4; ++k)
                    if (a <= xs[k + 1]) return t[k] + (t[k + 1] - t[k]) * (a - xs[k]) / (xs[k + 1] - xs[k]);
                return t[4];
            };
            for (int k = 0; k < 3; ++k) { sBand[k] = interp (sT[m][k]); kBand[k] = interp (kT[m][k]); }
            // sempre un passa-basso valido (limitato a 0,45 della frequenza di campionamento): passando da "nessun
            // filtro" a passa-basso con lo stato vecchio si sentiva un click (44,1 kHz sopra circa il 65%).
            // A 48 kHz e oltre il limite non interviene mai (20,6 kHz < 21,6 kHz): suono invariato.
            const double lpHz = jmin (20600.0 * std::pow (2.0, -a / 12.0), 0.45 * sampleRate);
            // a 0% il filtro esce dal percorso in dissolvenza (lpMix): l'effetto resta trasparente anche a 44,1 kHz.
            // Toglierlo di colpo lasciava il suo stato vecchio nel segnale: un click forte
            for (auto& s : lp) s.c = Biquad::pass2 (sampleRate, lpHz, 0.7071, false);
        }

    private:
        static constexpr int size = 1 << 13, mask = size - 1;
        float buf[2][size] {};
        int64 w = 0;
        double sampleRate = 48000.0, dMin = 192, jumpMin = 240, jumpMax = 720, dTrigger = 912;
        double dA = 600, dFade = 600, preDelay = 0, dCentre = 492, lastJump = 288;
        int spliceWait = 0, aWait = 0;
        float aNow = -1.0f, outNow = -1.0f, lpMix = -1.0f, fadeCorr = 1.0f;   // -1 = da impostare al primo blocco
        double jumpLong = 816;
        int fadeLen = 240, fadePos = -1;
        StereoBiquad lp[2];
        LR4 detX1, detX2, bandX1, bandX2;
        LR4AllPass bandAp;
        double env[3] {}, gainDb[3] {};
        float lastAmount = -1.0f; int lastMode = -1;

        // limitatore: minimo scorrevole + media mobile (entrambi lunghi "lookahead"), poi rilascio
        int lookahead = 48, limW = 0, limRing = 47;
        double boxSum = 0.0, limG = 1.0;
        // code a dimensione fissa (preparate in prepareToPlay): niente allocazioni nel thread audio
        std::vector<int64> holdT; std::vector<float> holdV; int holdHead = 0, holdTail = 0;   // minimo scorrevole (coda monotona)
        std::vector<float> boxV; int boxPos = 0;
        std::vector<float> limDelay;
        int64 limT = 0;

        float limiterGain (float req, double relC)
        {
            const int cap = (int) holdV.size();
            // minimo sugli ultimi "lookahead" campioni
            while (holdTail != holdHead && holdV[(size_t) ((holdTail - 1 + cap) % cap)] >= req) holdTail = (holdTail - 1 + cap) % cap;
            holdT[(size_t) holdTail] = limT; holdV[(size_t) holdTail] = req; holdTail = (holdTail + 1) % cap;
            while (holdT[(size_t) holdHead] <= limT - lookahead) holdHead = (holdHead + 1) % cap;
            ++limT;
            const float mn = holdV[(size_t) holdHead];
            // media mobile della stessa lunghezza: la discesa del guadagno e' una rampa, finisce sul picco
            boxSum += mn - boxV[(size_t) boxPos]; boxV[(size_t) boxPos] = mn; boxPos = (boxPos + 1) % lookahead;
            const double avg = boxSum / (double) lookahead;
            limG = avg < limG ? avg : avg + relC * (limG - avg);
            return (float) limG;
        }

        /** Protezione (una volta per blocco): stati ricorsivi non finiti (NaN/inf) azzerati. */
        void sanitizeStates()
        {
            if (! allFinite (env, 3) || ! allFinite (gainDb, 3)) { for (auto& e : env) e = 0.0; for (auto& g : gainDb) g = 0.0; }
            detX1.sanitize(); detX2.sanitize(); bandX1.sanitize(); bandX2.sanitize(); bandAp.sanitize();
            for (auto& f : lp) f.sanitize();
            if (! std::isfinite (limG) || ! std::isfinite (boxSum))
            {
                limG = 1.0;
                std::fill (boxV.begin(), boxV.end(), 1.0f); boxSum = (double) lookahead;
            }
        }

        inline float read (int c, double d) const
        {
            const double pos = (double) w - d;
            const int64 i = (int64) std::floor (pos);
            const float f = (float) (pos - (double) i);
            const float* s = buf[c];
            // 16 punti (seno cardinale finestrato): acuti interi e puliti. A 4 punti perdeva fino a 2 dB e sporcava sopra 10 kHz
            constexpr int half = PitchCorrector::sincHalf, phases = PitchCorrector::sincPhases;
            if (d >= (double) half)
            {
                const float ph = f * (float) phases;
                const int p = jmin (phases - 1, (int) ph);
                const float g = ph - (float) p;
                const float *h0 = PitchCorrector::sincTable().data() + p * 2 * half, *h1 = h0 + 2 * half;
                float y = 0.0f;
                for (int k = 0; k < 2 * half; ++k) y += s[(i - half + 1 + k) & mask] * (h0[k] + g * (h1[k] - h0[k]));
                return y;
            }
            const float xm1 = s[(i - 1) & mask], x0 = s[i & mask], x1 = s[(i + 1) & mask], x2 = s[(i + 2) & mask];
            // Hermite a 4 punti
            const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0;
        }

        /** Sceglie di quanto saltare in avanti: la correlazione piu' alta tra il punto attuale e quello nuovo,
            preferendo il salto piu' lungo tra quelli quasi migliori (ritardo medio piu' basso). */
        void startSplice()
        {
            const int win = fadeLen;
            fadeCorr = 1.0f;
            const int lMax = (int) jmin (jumpLong, dA - dMin), lMin = (int) jumpMin;
            if (lMax <= lMin) { dFade = jmax (dMin, dA - jumpMin); fadePos = 0; lastJump = dA - dFade; return; }
            const double base = (double) w - dA - preDelay;
            const int64 b0 = (int64) std::floor (base);
            auto mid = [&] (int64 k) { return buf[0][k & mask] + buf[1][k & mask]; };
            double e0 = 1.0e-12;
            for (int k = 0; k < win; ++k) { const float v = mid (b0 + k); e0 += (double) v * v; }
            // silenzio (sotto circa -70 dBFS): la giunta non si sente, si torna subito al ritardo centrale
            if (e0 / win < 4.0e-7)
            {
                const double L = jlimit ((double) lMin, (double) lMax, dA - dCentre);
                dFade = dA - L; lastJump = L; fadePos = 0;
                return;
            }
            // ricerca grossolana su campioni decimati: passo 2 a 48 kHz (e 44,1), proporzionale sopra (192 kHz: 8),
            // cosi' il costo resta quello di 48 kHz; poi rifinitura al campione solo vicino al migliore
            const int dec = jmax (1, (int) std::round (sampleRate / 48000.0)), step = 2 * dec;
            double scores[1024]; int count = 0; double best = -2.0;
            for (int L = lMin; L <= lMax && count < 1024; L += step, ++count)
            {
                double xy = 0.0, e1 = 1.0e-12;
                for (int k = 0; k < win; k += step)
                {
                    const float u = mid (b0 + k), v = mid (b0 + L + k);
                    xy += (double) u * v; e1 += (double) v * v;
                }
                scores[count] = xy / std::sqrt (e0 * e1);
                best = jmax (best, scores[count]);
            }
            // il salto piu' corto tra quelli quasi migliori = un periodo della voce: il ritardo resta quasi fermo
            int pick = 0;
            for (int k = 0; k < count; ++k)
                if (scores[k] >= best - 0.05 && (k == 0 || scores[k] >= scores[k - 1]) && (k + 1 >= count || scores[k] >= scores[k + 1])) { pick = k; break; }
            // rifinitura al campione e poi alla frazione di campione (parabola sui tre vicini)
            auto corrAt = [&] (int L)
            {
                double xy = 0.0, e1 = 1.0e-12;
                for (int k = 0; k < win; ++k) { const float u = mid (b0 + k), v = mid (b0 + L + k); xy += (double) u * v; e1 += (double) v * v; }
                return xy / std::sqrt (e0 * e1);
            };
            int L = lMin + step * pick;
            double cBest = corrAt (L);
            if (dec == 1)
            {
                for (int dl : { -1, 1 }) if (L + dl >= lMin && L + dl <= lMax) { const double c = corrAt (L + dl); if (c > cBest) { cBest = c; L += dl; } }
            }
            else
            {
                // griglia di passo 2 * dec: il massimo vero e' entro +-dec campioni dal punto scelto
                const int L0 = L;
                for (int dl = -dec; dl <= dec; ++dl)
                    if (dl != 0 && L0 + dl >= lMin && L0 + dl <= lMax) { const double c = corrAt (L0 + dl); if (c > cBest) { cBest = c; L = L0 + dl; } }
            }
            double frac = 0.0;
            if (L - 1 >= lMin && L + 1 <= lMax)
            {
                const double cm = corrAt (L - 1), cp = corrAt (L + 1), den = cm - 2.0 * cBest + cp;
                if (den < -1.0e-9) frac = jlimit (-0.5, 0.5, 0.5 * (cm - cp) / den);
            }
            // nessun punto che combacia bene nel tratto disponibile (voce piu' grave del salto possibile): si aspetta un po'.
            // 0,9 e non 0,7: a 70 Hz un falso ciclo corto passava 0,7 e il ciclo vero non si raggiungeva mai
            if (cBest < 0.9 && dA < dTrigger) { spliceWait = (int) (0.004 * sampleRate); return; }
            if (cBest < 0.7)
            {
                // nessun punto buono neanche aspettando (suono non periodico): si torna al ritardo centrale
                const double Lc = jlimit ((double) lMin, (double) lMax, dA - dCentre);
                fadeCorr = (float) jlimit (0.0, 1.0, corrAt ((int) Lc));
                dFade = dA - Lc; lastJump = Lc; fadePos = 0;
                return;
            }
            // il punto di partenza dell'analisi e' "base" (frazionario): si salta della stessa quantita'
            dFade = dA - ((double) L + frac);
            lastJump = (double) L + frac;
            fadeCorr = (float) jlimit (0.0, 1.0, cBest);
            fadePos = 0;
        }
    };
}
