#pragma once
// Compressore di banda: comprime solo una banda (passa-alto + passa-basso Linkwitz-Riley 24 dB/ottava) con un EQ
// dinamico a fase minima: a riposo il segnale passa intatto, la fase cambia solo mentre comprime e la latenza e'
// il look-ahead scelto + 1 ms (con 1 ms: 2 ms = 96 campioni a 48 kHz; look-ahead 0 = nessuna latenza). Curve di guadagno, tempi di attacco/rilascio e forma del
// filtro sono ricavati dalle misure di un compressore multibanda commerciale in modo "fase dinamica", cosi' con le
// stesse impostazioni il risultato e' lo stesso. Incluso da AuditionEffects.h.
#include "DynamicBandCurves.h"

namespace AuditionFx
{
    class DynamicBand : public EffectBase
    {
    public:
        explicit DynamicBand (const Info& i) : EffectBase (i)
        {
            lowF      = addFloat ("low", "Inizio banda", 10.0f, 20000.0f, 158.03f, "Hz", 1, 600.0f);
            highF     = addFloat ("high", "Fine banda", 10.0f, 20000.0f, 632.12f, "Hz", 1, 600.0f);
            threshold = addFloat ("threshold", "Soglia", -60.0f, 0.0f, -24.39f, "dB", 2);
            range     = addFloat ("range", "Riduzione massima (range)", 0.0f, 30.0f, 6.0f, "dB", 2);
            ratio     = addFloat ("ratio", "Rapporto", 1.0f, 100.0f, 4.0f, ":1", 2, 4.0f);
            knee      = addFloat ("knee", "Ginocchio (knee)", 0.0f, 48.0f, 24.0f, "dB", 2);
            attack    = addFloat ("attack", "Attacco", 0.0f, 100.0f, 20.0f, "%", 1);
            release   = addFloat ("release", "Rilascio", 0.0f, 100.0f, 20.0f, "%", 1);
            lookahead = addFloat ("lookahead", "Look-ahead", 0.0f, 20.0f, 1.0f, "ms", 2);
            outGain   = addFloat ("gain", "Guadagno di output", -24.0f, 24.0f, 0.0f, "dB", 1);
            latency.watch (lookahead);
        }

        AudioParameterFloat *lowF, *highF, *threshold, *range, *ratio, *knee, *attack, *release, *lookahead, *outGain;

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        // --- tempi misurati: percentuale -> costanti di tempo (ms) ---
        /** Attacco: un polo sulla riduzione (dB). */
        static double attackMs (double pct)
        {
            static const double t[] = { 0.03, 0.12, 0.45, 2.19, 6.76, 16.2, 33.9, 63.1, 107.2, 169.8, 263.0 };
            return interpLog (t, pct);
        }
        /** Rilascio: due poli in serie sulla riduzione (veloce poi lento). */
        static void releaseMs (double pct, double& fast, double& slow)
        {
            static const double t1[] = { 108.6, 109.6, 118.0, 127.1, 138.0, 185.4, 293.8, 401.8, 666.8, 1690.4, 2013.7 };
            static const double t2[] = { 2.99, 5.3, 41.69, 85.51, 135.52, 148.59, 177.01, 205.12, 304.79, 580.76, 731.14 };
            const double a = interpLog (t1, pct), b = interpLog (t2, pct);
            fast = jmin (a, b); slow = jmax (a, b);
        }

        /** Riduzione statica (dB) a "over" dB sopra la soglia, per ginocchio/range/rapporto dati. */
        static void buildCurve (double kneeDb, double rangeDb, double ratioV, float* out)
        {
            using namespace DynBandCurves;
            const double s = 1.0 - 1.0 / jmax (1.0, ratioV);
            // il parametro va fino a 48 dB ma le curve misurate arrivano a 30: oltre si usa la curva a 30 dB
            // (range del parametro lasciato com'e' per non rompere sessioni salvate e automazioni)
            int ki; double kf; axisPos (kneeAxis, numKnee, jlimit (0.0, 30.0, kneeDb), ki, kf);
            const double rg = jlimit (0.0, 30.0, rangeDb);
            int ri; double rf; axisPos (rangeAxis, numRange, jmax ((double) rangeAxis[0], rg), ri, rf);
            const double rScale = rg < rangeAxis[0] ? rg / rangeAxis[0] : 1.0;        // range sotto 0,75 dB: in scala
            int si; double sf; axisPos (ratioAxis, numRatio, jmax ((double) ratioAxis[0], s), si, sf);
            const double sScale = s < ratioAxis[0] ? s / ratioAxis[0] : 1.0;          // rapporti sotto 1,1:1: in scala
            for (int p = 0; p < numPoints; ++p)
            {
                double v = 0.0;
                for (int a = 0; a < 2; ++a)
                    for (int b = 0; b < 2; ++b)
                        for (int c = 0; c < 2; ++c)
                        {
                            const double w = (a ? kf : 1.0 - kf) * (b ? rf : 1.0 - rf) * (c ? sf : 1.0 - sf);
                            if (w > 0.0)
                                v += w * gr[jmin (ki + a, numKnee - 1)][jmin (ri + b, numRange - 1)][jmin (si + c, numRatio - 1)][p];
                        }
                out[p] = (float) (v * rScale * sScale);
            }
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            const int cap = (int) std::ceil (0.0305 * sr) + 4;
            for (auto& d : delay) d.assign ((size_t) cap, 0.0f);
            maRing.assign ((size_t) cap, 0.0f); maRing2.assign ((size_t) cap, 0.0f);
            dPos = 0; maLen = -1;
            y0 = y1 = yc = z1 = z2 = ov = 0.0;
            mxW = jmax (1, roundToInt (sr * (100.0 / 48000.0)));
            mxVal.assign ((size_t) mxW + 2, 0.0); mxIdx.assign ((size_t) mxW + 2, 0);
            mxHead = mxCount = 0; mxT = 0;
            for (auto& h : scHist) for (auto& v : h) v = 0.0;
            for (auto& f : sc) f.reset();
            for (auto& f : dyn) f.reset();
            scLo = scHi = -1.0;   // filtri del rilevatore ricalcolati alla nuova frequenza di campionamento
            table.assign (maxEntries + 2, {});
            tableNext.assign (maxEntries + 2, {});
            builtLo = builtHi = -1.0; builtUpTo = -1;
            nextLo = nextHi = -1.0; nextUpTo = -2;
            latency.update();
            meterA = 0.0f;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (nc == 0 || delay[0].empty()) return;
            for (auto& f : sc) f.sanitize();
            for (auto& f : dyn) f.sanitize();
            if (! std::isfinite (y0) || ! std::isfinite (y1) || ! std::isfinite (yc) || ! std::isfinite (z1) || ! std::isfinite (z2) || ! std::isfinite (ov)) y0 = y1 = yc = z1 = z2 = ov = 0.0;

            // filtri della banda (rilevatore) e tabella del filtro dinamico se sono cambiati gli incroci
            const double fLo = lowF->get(), fHi = jmax ((double) highF->get(), fLo * 1.01);
            if (fLo != scLo || fHi != scHi)
            {
                scLo = fLo; scHi = fHi;
                const double q = 1.0 / std::sqrt (2.0), ny = 0.45 * sampleRate;
                sc[0].c = sc[1].c = Biquad::pass2 (sampleRate, jmin (fLo, ny), q, true);
                sc[2].c = sc[3].c = Biquad::pass2 (sampleRate, jmin (fHi, ny), q, false);
            }
            const double maxGr = range->get();
            ensureTable (fLo, fHi, maxGr, n);

            float curve[DynBandCurves::numPoints];
            buildCurve (knee->get(), maxGr, ratio->get(), curve);
            const double thr = threshold->get();
            // tempi tarati sulla riduzione di Pro-MB con la voce (attacco e rilascio 20%, quattro livelli),
            // scalati con le tabelle misurate sui gradini
            const double atkMs = attackMs (attack->get());
            double rf, rs; releaseMs (release->get(), rf, rs);
            const double cA = coef (atkMs * 1.9667, sampleRate), cH = coef (atkMs * 0.7378, sampleRate);
            const double cF = coef (rf * 1.4174, sampleRate), cS = coef (rs * 0.17727, sampleRate);
            const double cC = coef (rs * 0.38423, sampleRate), cCls = coef (0.066, sampleRate);
            const double cO = coef (41.31, sampleRate);
            const float outG = (float) fromDb (outGain->get());

            int la = latency.get();
            if (la != lookaheadSamples()) latency.requestUpdate();
            la = jlimit (0, (int) delay[0].size() - 3, la);
            if (la != maLen) resetLookahead (la);

            const int cap = (int) delay[0].size();
            float peakGr = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                // rilevatore: picco della banda (canali collegati)
                double pk = 0.0;
                for (int c = 0; c < nc; ++c)
                {
                    const float x = b.getSample (c, i);
                    delay[(size_t) c][(size_t) dPos] = x;
                    const float s = sc[3].process (sc[2].process (sc[1].process (sc[0].process (x, c), c), c), c);
                    // picco quasi reale: campione e tre punti intermedi (Lagrange cubico) tra i due precedenti
                    auto& h = scHist[c];
                    const double a0 = h[0], a1 = h[1], a2 = h[2], a3 = s;
                    h[0] = a1; h[1] = a2; h[2] = a3;
                    double m = std::abs (a3);
                    for (const auto& w : lagr) m = jmax (m, std::abs (w[0] * a0 + w[1] * a1 + w[2] * a2 + w[3] * a3));
                    pk = jmax (pk, m);
                }
                pk = slideMax (pk);
                const double over = (pk > 1.0e-10 ? dB (pk) : -200.0) - thr;
                // spinta d'attacco: oltre +20,6 dB il livello sale di 0,47 dB che si esauriscono in ~41 ms
                const double u = over > 20.604 ? 1.0 : 0.0;
                ov = u + cO * (ov - u);
                const double tgt = curveAt (curve, over + 0.471 * (u - ov), maxGr);


                // tenuta breve dei picchi (toglie l'ondulazione della forma d'onda), attacco a un polo e rilascio veloce
                if (tgt > y0) y0 = tgt; else y0 = tgt + cH * (y0 - tgt);
                if (y0 > y1) y1 = y0 + cA * (y1 - y0); else y1 = y0 + cF * (y1 - y0);
                // parte lenta del rilascio: si carica (~47 ms) solo mentre la compressione dura, poi scende con i due poli
                if (tgt > yc) yc = tgt; else yc = tgt + cCls * (yc - tgt);
                if (yc >= z1) z1 = y1 + cC * (z1 - y1); else z1 = yc + cF * (z1 - yc);
                if (z1 >= z2) z2 = z1; else z2 = z1 + cS * (z2 - z1);
                double gr = jmax (0.0, y1 - z1 + z2);
                if (la > 0)
                {
                    // look-ahead: la riduzione arriva in rampa (due medie mobili di meta' look-ahead) e completa
                    // proprio quando il picco raggiunge l'uscita
                    const float v = (float) gr0();
                    ma1Sum += v - maRing[(size_t) maPos];  maRing[(size_t) maPos] = v;
                    const double m1 = ma1Sum / maHalfA;
                    ma2Sum += m1 - maRing2[(size_t) maPos2]; maRing2[(size_t) maPos2] = (float) m1;
                    gr = ma2Sum / maHalfB;
                    if (++maPos >= maHalfA) { maPos = 0; ma1Sum = 0.0; for (int k = 0; k < maHalfA; ++k) ma1Sum += maRing[(size_t) k]; }
                    if (++maPos2 >= maHalfB) { maPos2 = 0; ma2Sum = 0.0; for (int k = 0; k < maHalfB; ++k) ma2Sum += maRing2[(size_t) k]; }
                }
                const double g = jlimit (0.0, maxGr, gr);
                peakGr = jmax (peakGr, (float) g);

                // EQ dinamico a fase minima: coefficienti dalla tabella (interpolati)
                Biquad s1, s2;
                coeffsAt (g, s1, s2);
                dyn[0].c = dyn[2].c = s1; dyn[1].c = dyn[3].c = s2;
                const int rd = (dPos - la + 2 * cap) % cap;
                for (int c = 0; c < nc; ++c)
                {
                    const float x = delay[(size_t) c][(size_t) rd];
                    b.setSample (c, i, dyn[3].process (dyn[2].process (dyn[1].process (dyn[0].process (x, c), c), c), c) * outG);
                }
                dPos = (dPos + 1) % cap;
            }
            for (int c = nc; c < b.getNumChannels(); ++c) b.clear (c, 0, n);
            meterA = peakGr;
        }

        // --- forma del filtro dinamico: |1 + (g - 1)|H(f)|| con H = passa-alto LR4 * passa-basso LR4, a fase minima ---
        struct Sections { Biquad a, b; std::complex<double> roots[4]; };
        static constexpr double grStep = 0.05;
        static constexpr int maxEntries = 601;   // 0..30 dB

        /** Due biquad (fase minima) per la riduzione g (dB) con incroci fLo/fHi; roots: radici di partenza (in u = s^2),
            aggiornate. Fattorizzazione spettrale di |P(jw)|^2 + (g - 1) wh^4 w^4 (P = denominatori Butterworth del
            passa-banda): Q/P ha modulo sqrt(1 + (g - 1)|H|), quindi le due sezioni si applicano due volte (come LR4 = BW2^2). */
        static void sectionsFor (double sr, double fLo, double fHi, double grDb, std::complex<double>* roots, Biquad& outA, Biquad& outB)
        {
            using C = std::complex<double>;
            const double K = 2.0 * sr;
            const double w1 = K * std::tan (MathConstants<double>::pi * jmin (fLo, 0.45 * sr) / sr);
            const double w2 = K * std::tan (MathConstants<double>::pi * jmin (fHi, 0.45 * sr) / sr);
            const double w0 = std::sqrt (w1 * w2), a = w1 / w0, bb = w2 / w0, r2 = std::sqrt (2.0);
            const double p3 = r2 * (a + bb), p2 = a * a + bb * bb + 2 * a * bb, p1 = r2 * (a * bb * bb + a * a * bb), p0 = a * a * bb * bb;
            const double g = std::pow (10.0, -grDb / 20.0);
            const double c3 = 2 * p2 - p3 * p3, c2 = p2 * p2 + 2 * p0 - 2 * p1 * p3 + (g - 1.0) * std::pow (bb, 4.0), c1 = 2 * p0 * p2 - p1 * p1, c0 = p0 * p0;
            auto f = [&] (C u) { return (((u + c3) * u + c2) * u + c1) * u + c0; };
            for (int it = 0; it < 200; ++it)   // Durand-Kerner partendo dalle radici precedenti
            {
                double change = 0.0;
                for (int k = 0; k < 4; ++k)
                {
                    C den (1.0, 0.0);
                    for (int j = 0; j < 4; ++j) if (j != k) den *= roots[k] - roots[j];
                    if (std::abs (den) < 1.0e-300) den = C (1.0e-12, 1.0e-12);
                    const C d = f (roots[k]) / den;
                    roots[k] -= d;
                    // criterio relativo: con bande larghe le radici arrivano a ~1000 e un errore assoluto di 1e-14
                    // e' sotto la precisione del double (non convergeva mai: sempre 200 iterazioni); per radici
                    // di modulo <= 1 resta identico a prima
                    change = jmax (change, std::abs (d) / jmax (1.0, std::abs (roots[k])));
                }
                if (change < 1.0e-14) break;   // relativo al modulo della radice (vedi sopra)
            }
            // s = -sqrt(u): radici nel semipiano sinistro; coppie (0,1) col passa-alto, (2,3) col passa-basso
            C s[4];
            for (int k = 0; k < 4; ++k) s[k] = -std::sqrt (roots[k]);
            auto quad = [&] (C x, C y, double& q1, double& q0) { q1 = -(x + y).real() * w0; q0 = (x * y).real() * w0 * w0; };
            double qa1, qa0, qb1, qb0;
            quad (s[0], s[1], qa1, qa0);
            quad (s[2], s[3], qb1, qb0);
            auto bil = [K] (double n1, double n0, double d1, double d0)
            {
                return Biquad::norm (K * K + n1 * K + n0, 2 * n0 - 2 * K * K, K * K - n1 * K + n0,
                                     K * K + d1 * K + d0, 2 * d0 - 2 * K * K, K * K - d1 * K + d0);
            };
            outA = bil (qa1, qa0, r2 * w1, w1 * w1);
            outB = bil (qb1, qb0, r2 * w2, w2 * w2);
        }

        /** Radici di partenza (g = 0 dB): quelle dei due denominatori, in u = s^2 e normalizzate. */
        static void startRoots (double sr, double fLo, double fHi, std::complex<double>* roots)
        {
            const double K = 2.0 * sr;
            const double w1 = K * std::tan (MathConstants<double>::pi * jmin (fLo, 0.45 * sr) / sr);
            const double w2 = K * std::tan (MathConstants<double>::pi * jmin (fHi, 0.45 * sr) / sr);
            const double w0 = std::sqrt (w1 * w2), a = w1 / w0, bb = w2 / w0;
            roots[0] = { 0.0, -a * a }; roots[1] = { 0.0, a * a };
            roots[2] = { 0.0, -bb * bb }; roots[3] = { 0.0, bb * bb };
        }

    private:
        double sampleRate = 48000.0;
        StereoBiquad sc[4], dyn[4];
        double scLo = -1.0, scHi = -1.0;
        std::vector<float> delay[2];
        std::vector<float> maRing, maRing2;
        int dPos = 0, maPos = 0, maPos2 = 0, maLen = -1, maHalfA = 1, maHalfB = 1;
        double ov = 0.0, ma1Sum = 0.0, ma2Sum = 0.0, y0 = 0.0, y1 = 0.0, yc = 0.0, z1 = 0.0, z2 = 0.0;
        // massimo scorrevole del rilevatore (circa 2 ms, coda monotona)
        std::vector<double> mxVal; std::vector<int64> mxIdx;
        double scHist[2][3] {};
        // pesi di Lagrange a 4 punti per t = 1,25 / 1,5 / 1,75 (tra il secondo e il terzo campione)
        static constexpr double lagr[3][4] = {
            { -0.0546875,  0.8203125,  0.2734375, -0.0390625 },
            { -0.0625,     0.5625,     0.5625,    -0.0625 },
            { -0.0390625,  0.2734375,  0.8203125, -0.0546875 } };
        int mxHead = 0, mxCount = 0, mxW = 100; int64 mxT = 0;
        double slideMax (double v)
        {
            const int q = (int) mxVal.size();
            while (mxCount > 0 && mxVal[(size_t) ((mxHead + mxCount - 1) % q)] <= v) --mxCount;
            const int pos = (mxHead + mxCount) % q;
            mxVal[(size_t) pos] = v; mxIdx[(size_t) pos] = mxT; ++mxCount;
            while (mxIdx[(size_t) mxHead] <= mxT - mxW) { mxHead = (mxHead + 1) % q; --mxCount; }
            ++mxT;
            return mxVal[(size_t) mxHead];
        }

        struct Entry { Biquad a, b; };
        std::vector<Entry> table;
        double builtLo = -1.0, builtHi = -1.0;
        int builtUpTo = -1;
        int samplesSinceBuild = 0;   // campioni dall'ultima ricostruzione per cambio degli incroci
        std::complex<double> contRoots[4];
        // tabella in costruzione (incroci cambiati): completata a pezzi, poi scambiata con quella in uso
        std::vector<Entry> tableNext;
        std::complex<double> nextRoots[4];
        double nextLo = -1.0, nextHi = -1.0;
        int nextUpTo = -2;   // -2: nessuna costruzione in corso

        LatencyFollower latency { *this, [this] { return lookaheadSamples(); }, 0 };
        /** Ritardo del segnale: look-ahead + 1 ms di anticipo in piu' (Pro-MB anticipa la riduzione di ~2 ms con
            look-ahead 1 ms grazie alla sua latenza globale); la rampa dura quanto il look-ahead. */
        int lookaheadSamples() const
        {
            const double l = lookahead->get();
            return l > 0.0 ? roundToInt ((l + 1.0) * 0.001 * sampleRate) : 0;
        }

        template <size_t N>
        static double interpLog (const double (&t)[N], double pct)
        {
            const double x = jlimit (0.0, 100.0, pct) / 10.0;
            const int i = jmin ((int) N - 2, (int) x);
            const double fr = x - i;
            return std::exp (std::log (t[i]) * (1.0 - fr) + std::log (t[i + 1]) * fr);
        }

        static void axisPos (const float* ax, int n, double v, int& i, double& fr)
        {
            if (v <= ax[0]) { i = 0; fr = 0.0; return; }
            for (i = 0; i < n - 1; ++i)
                if (v <= ax[i + 1]) { fr = (v - ax[i]) / (ax[i + 1] - ax[i]); return; }
            i = n - 1; fr = 0.0;
        }

        static double curveAt (const float* curve, double over, double maxGr)
        {
            using namespace DynBandCurves;
            const double x = (over - overStart) / overStep;
            if (x <= 0.0) return 0.0;
            if (x >= numPoints - 1)
            {
                const double slope = (curve[numPoints - 1] - curve[numPoints - 2]);
                return jlimit (0.0, maxGr, (double) curve[numPoints - 1] + slope * (x - (numPoints - 1)));
            }
            const int i = (int) x;
            const double fr = x - i;
            return curve[i] + fr * (curve[i + 1] - curve[i]);
        }

        double gr0() const { return jmax (0.0, y1 - z1 + z2); }
        void resetLookahead (int la)
        {
            maLen = la;
            const int rl = jmax (1, la - roundToInt (0.001 * sampleRate));            // rampa = look-ahead (senza il ms di anticipo)
            maHalfA = jmax (1, (rl + 1) / 2); maHalfB = jmax (1, rl - maHalfA + 1);
            maPos = maPos2 = 0;
            std::fill (maRing.begin(), maRing.end(), (float) gr0());
            std::fill (maRing2.begin(), maRing2.end(), (float) gr0());
            ma1Sum = gr0() * maHalfA; ma2Sum = gr0() * maHalfB;
        }

        /** Tabella dei coefficienti da 0 al range richiesto (passi di 0,05 dB), ricostruita se cambiano gli incroci.
            Si estende solo quando serve: con 6 dB di range sono ~120 fattorizzazioni (qualche decina di microsecondi).
            Quando gli incroci cambiano la nuova tabella si costruisce a pezzi (48 voci per blocco) mentre si usa la
            vecchia, poi si scambiano: niente picchi di CPU in un solo blocco. A incroci fermi la tabella finale e'
            identica (si riparte sempre dalle radici di partenza). */
        void ensureTable (double fLo, double fHi, double maxGr, int numSamples)
        {
            if (table.empty()) return;
            const int need = jlimit (1, maxEntries, (int) std::ceil (maxGr / grStep) + 1);
            samplesSinceBuild = jmin (samplesSinceBuild + numSamples, 1 << 30);
            if (builtUpTo < 0)
            {
                // prima costruzione (dopo prepareToPlay): subito, serve almeno una voce
                builtLo = fLo; builtHi = fHi; samplesSinceBuild = 0;
                startRoots (sampleRate, fLo, fHi, contRoots);
            }
            else if ((fLo != builtLo || fHi != builtHi) && nextUpTo < -1 && samplesSinceBuild >= roundToInt (0.02 * sampleRate))
            {
                // incroci cambiati: la nuova tabella si costruisce a pezzi in secondo piano, quella attuale resta in uso
                nextLo = fLo; nextHi = fHi; nextUpTo = -1; samplesSinceBuild = 0;
                startRoots (sampleRate, fLo, fHi, nextRoots);
            }
            if (nextUpTo >= -1)
            {
                for (int budget = 48; nextUpTo < need && budget > 0; --budget)
                {
                    ++nextUpTo;
                    sectionsFor (sampleRate, nextLo, nextHi, nextUpTo * grStep, nextRoots, tableNext[(size_t) nextUpTo].a, tableNext[(size_t) nextUpTo].b);
                }
                if (nextUpTo >= need)
                {
                    std::swap (table, tableNext);   // scambio dei puntatori: nessuna allocazione
                    builtLo = nextLo; builtHi = nextHi; builtUpTo = nextUpTo;
                    std::copy (std::begin (nextRoots), std::end (nextRoots), std::begin (contRoots));
                    nextUpTo = -2;
                }
            }
            while (builtUpTo < need)
            {
                ++builtUpTo;
                sectionsFor (sampleRate, builtLo, builtHi, builtUpTo * grStep, contRoots, table[(size_t) builtUpTo].a, table[(size_t) builtUpTo].b);
            }
        }

        void coeffsAt (double g, Biquad& a, Biquad& b) const
        {
            const double x = jlimit (0.0, jmax (0.0, (double) builtUpTo - 1.0e-9), g / grStep);
            const int i = (int) x;
            const double fr = x - i;
            auto mix = [fr] (const Biquad& p, const Biquad& q)
            {
                return Biquad { p.b0 + fr * (q.b0 - p.b0), p.b1 + fr * (q.b1 - p.b1), p.b2 + fr * (q.b2 - p.b2), p.a1 + fr * (q.a1 - p.a1), p.a2 + fr * (q.a2 - p.a2) };
            };
            const auto& e0 = table[(size_t) i];
            const auto& e1 = table[(size_t) jmin (i + 1, builtUpTo)];
            a = mix (e0.a, e1.a); b = mix (e0.b, e1.b);
        }
    };
}
