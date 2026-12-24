#pragma once
// Conversione di frequenza usata dagli effetti con reti a 48 kHz (NoiseReduction.h, VoiceDereverb.h, VoiceRestore.h).

namespace AuditionFx
{
    //==============================================================================
    /** Conversione di frequenza a seno cardinale finestrato (Kaiser, circa 80 dB). L'interpolazione di Lagrange a 5 punti
        toglieva fino a 6 dB a 18 kHz e, senza passa-basso, ripiegava nell'udibile cio' che stava oltre 24 kHz.
        L'uscita m vale l'ingresso all'istante m * ratio - half: ritardo esatto di "half" campioni d'ingresso. */
    struct SincResampler
    {
        static constexpr int phases = 128;
        static int halfFor (double inRate, double outRate) { return (int) std::ceil (32.0 * jmax (1.0, inRate / outRate)); }

        void prepare (double inRate, double outRate)
        {
            half = halfFor (inRate, outRate);
            const int len = 2 * half;
            const double fc = 0.94 * jmin (1.0, outRate / inRate), beta = 8.0;
            auto i0 = [] (double x) { double a = 1.0, y = 1.0; for (int k = 1; k < 40; ++k) { a *= (x * 0.5 / k) * (x * 0.5 / k); y += a; } return y; };
            table.assign ((size_t) ((phases + 1) * len), 0.0f);
            for (int p = 0; p <= phases; ++p)
            {
                double sum = 0.0;
                std::vector<double> t ((size_t) len);
                for (int k = 0; k < len; ++k)
                {
                    const double x = (double) (k - half + 1) - (double) p / phases, u = x / half;
                    const double a = MathConstants<double>::pi * x * fc;
                    t[(size_t) k] = std::abs (u) >= 1.0 ? 0.0 : (std::abs (a) < 1.0e-9 ? 1.0 : std::sin (a) / a) * i0 (beta * std::sqrt (1.0 - u * u));
                    sum += t[(size_t) k];
                }
                for (int k = 0; k < len; ++k) table[(size_t) (p * len + k)] = (float) (t[(size_t) k] / sum);
            }
            hist.assign ((size_t) (2 * len), 0.0f);
            reset();
        }
        void reset() { std::fill (hist.begin(), hist.end(), 0.0f); w = 0; pos = 1.0; }

        /** Produce numOut campioni; restituisce quanti campioni d'ingresso ha usato. */
        int process (double ratio, const float* in, float* out, int numOut)
        {
            const int len = 2 * half;
            int used = 0;
            for (int m = 0; m < numOut; ++m)
            {
                while (pos >= 1.0)
                {
                    hist[(size_t) w] = hist[(size_t) (w + len)] = in[used++];
                    if (++w >= len) w = 0;
                    pos -= 1.0;
                }
                const double ph = pos * phases;
                const int p = jmin (phases - 1, (int) ph);
                const float g = (float) (ph - p);
                const float *x = hist.data() + w, *h0 = table.data() + p * len, *h1 = h0 + len;
                float y = 0.0f;
                for (int k = 0; k < len; ++k) y += x[k] * (h0[k] + g * (h1[k] - h0[k]));
                out[m] = y;
                pos += ratio;
            }
            return used;
        }

        int half = 32, w = 0;
        double pos = 1.0;
        std::vector<float> table, hist;
    };
}
