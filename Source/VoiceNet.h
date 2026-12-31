#pragma once
// Rete "Voce": pulizia della voce (rumore e riverbero) con 10 ms di ritardo. Rete causale propria, addestrata da zero;
// pesi in VoiceNetWeights.h (mezza precisione). Lavora a 48 kHz, passo 240 campioni; nessuna allocazione dopo la creazione.
// Finestra d'analisi asimmetrica di 2048 campioni e sintesi di 480: buona risoluzione sui bassi con ritardo corto.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#if defined (_M_X64) || defined (__x86_64__)
 #include <immintrin.h>
 #define VN_AVX2 1
 #if defined (_MSC_VER) && ! defined (__clang__)
  #define VN_TARGET
 #else
  #define VN_TARGET __attribute__ ((target ("avx2,fma")))
 #endif
#endif

namespace VoiceNet
{
    constexpr int fftN = 2048, hop = 240, syn = 480, bins = fftN / 2 + 1, bands = 192, loBands = 144;
    constexpr int latency = syn;   // campioni a 48 kHz, blocco compreso

    /** Una rete pronta all'uso: i pesi di VoiceNetWeights.h (misure e numeri a 16 bit). */
    struct Model { int nIn, nOut, c1, c2, c3, h, blocks, count; const uint16_t* data; };

    namespace detail
    {
        inline float half (uint16_t v)
        {
            const uint32_t s = (uint32_t) (v & 0x8000) << 16; const int e = (v >> 10) & 31; const uint32_t m = v & 1023;
            if (e == 0) { const float f = (float) m * 5.9604644775390625e-8f; return s ? -f : f; }
            const uint32_t b = s | (uint32_t) (e + 112) << 23 | m << 13; float f; std::memcpy (&f, &b, 4); return f;
        }
        inline int up8 (int n) { return (n + 7) & ~7; }

        /** Matrice per vettore: righe d'uscita a gruppi di 8, pesi per colonna. y += W x */
        struct Mat
        {
            int in = 0, out = 0, pad = 0; std::vector<float> w;     // w[j * pad + i]
            void init (int i, int o) { in = i; out = o; pad = up8 (o); w.assign ((size_t) (i * pad), 0.0f); }
        };

        struct Base
        {
            /** Y[f] += W X[f] per tante righe f. */
            static void mulAddRows (const Mat& m, int rows, const float* x, int sx, float* y, int sy)
            { for (int f = 0; f < rows; ++f) mulAdd (m.w.data(), m.pad, m.in, x + f * sx, y + f * sy); }
            static void mulAdd (const float* w, int pad, int in, const float* x, float* y)
            {
                for (int j = 0; j < in; ++j) { const float a = x[j]; if (a == 0.0f) continue; const float* q = w + j * pad; for (int i = 0; i < pad; ++i) y[i] += a * q[i]; }
            }
            static float e (float x) { return std::exp (x); }
            static void gruStep (const float* a, const float* b, float* s, int h)   // a = Wx + b, b = Uh + b ; ordine r, z, n
            {
                for (int i = 0; i < h; ++i)
                {
                    const float r = 1.0f / (1.0f + e (-(a[i] + b[i]))), z = 1.0f / (1.0f + e (-(a[h + i] + b[h + i])));
                    const float n = std::tanh (a[2 * h + i] + r * b[2 * h + i]);
                    s[i] = (1.0f - z) * n + z * s[i];
                }
            }
        };
       #if VN_AVX2
        struct Avx2
        {
            /** Y[f] += W X[f] per tante righe f: i pesi si leggono una volta ogni sei righe. Stesse somme nello stesso ordine di mulAdd. */
            VN_TARGET static void mulAddRows (const Mat& m, int rows, const float* x, int sx, float* y, int sy)
            {
                const int pad = m.pad, in = m.in; int f = 0;
                for (; f + 6 <= rows; f += 6)
                {
                    const float* X = x + f * sx; float* Y = y + f * sy; int i = 0;
                    for (; i + 16 <= pad; i += 16)
                    {
                        __m256 a[6], b[6]; for (int r = 0; r < 6; ++r) { a[r] = _mm256_loadu_ps (Y + r * sy + i); b[r] = _mm256_loadu_ps (Y + r * sy + i + 8); }
                        __m256 a0=a[0],a1=a[1],a2=a[2],a3=a[3],a4=a[4],a5=a[5],b0=b[0],b1=b[1],b2=b[2],b3=b[3],b4=b[4],b5=b[5]; const float* q = m.w.data() + i;
                        for (int j = 0; j < in; ++j, q += pad)
                        {
                            const __m256 u = _mm256_loadu_ps (q), v = _mm256_loadu_ps (q + 8); __m256 k;
                            k = _mm256_broadcast_ss (X + j); a0 = _mm256_fmadd_ps (k, u, a0); b0 = _mm256_fmadd_ps (k, v, b0);
                            k = _mm256_broadcast_ss (X + sx + j); a1 = _mm256_fmadd_ps (k, u, a1); b1 = _mm256_fmadd_ps (k, v, b1);
                            k = _mm256_broadcast_ss (X + 2 * sx + j); a2 = _mm256_fmadd_ps (k, u, a2); b2 = _mm256_fmadd_ps (k, v, b2);
                            k = _mm256_broadcast_ss (X + 3 * sx + j); a3 = _mm256_fmadd_ps (k, u, a3); b3 = _mm256_fmadd_ps (k, v, b3);
                            k = _mm256_broadcast_ss (X + 4 * sx + j); a4 = _mm256_fmadd_ps (k, u, a4); b4 = _mm256_fmadd_ps (k, v, b4);
                            k = _mm256_broadcast_ss (X + 5 * sx + j); a5 = _mm256_fmadd_ps (k, u, a5); b5 = _mm256_fmadd_ps (k, v, b5);
                        }
                        const __m256 A[6] { a0,a1,a2,a3,a4,a5 }, B[6] { b0,b1,b2,b3,b4,b5 }; for (int r = 0; r < 6; ++r) { _mm256_storeu_ps (Y + r * sy + i, A[r]); _mm256_storeu_ps (Y + r * sy + i + 8, B[r]); }
                    }
                    for (; i < pad; i += 8) for (int r = 0; r < 6; ++r)
                    { __m256 a = _mm256_loadu_ps (Y + r * sy + i); const float* q = m.w.data() + i; for (int j = 0; j < in; ++j, q += pad) a = _mm256_fmadd_ps (_mm256_broadcast_ss (X + r * sx + j), _mm256_loadu_ps (q), a); _mm256_storeu_ps (Y + r * sy + i, a); }
                }
                for (; f < rows; ++f) mulAdd (m.w.data(), pad, in, x + f * sx, y + f * sy);
            }
            VN_TARGET static void mulAdd (const float* w, int pad, int in, const float* x, float* y)
            {
                int i = 0;
                for (; i + 48 <= pad; i += 48)
                {
                    __m256 a = _mm256_loadu_ps (y + i), b = _mm256_loadu_ps (y + i + 8), c = _mm256_loadu_ps (y + i + 16), d = _mm256_loadu_ps (y + i + 24), e = _mm256_loadu_ps (y + i + 32), f = _mm256_loadu_ps (y + i + 40);
                    const float* q = w + i;
                    for (int j = 0; j < in; ++j, q += pad)
                    {
                        const __m256 v = _mm256_broadcast_ss (x + j);
                        a = _mm256_fmadd_ps (v, _mm256_loadu_ps (q), a); b = _mm256_fmadd_ps (v, _mm256_loadu_ps (q + 8), b); c = _mm256_fmadd_ps (v, _mm256_loadu_ps (q + 16), c);
                        d = _mm256_fmadd_ps (v, _mm256_loadu_ps (q + 24), d); e = _mm256_fmadd_ps (v, _mm256_loadu_ps (q + 32), e); f = _mm256_fmadd_ps (v, _mm256_loadu_ps (q + 40), f);
                    }
                    _mm256_storeu_ps (y + i, a); _mm256_storeu_ps (y + i + 8, b); _mm256_storeu_ps (y + i + 16, c); _mm256_storeu_ps (y + i + 24, d); _mm256_storeu_ps (y + i + 32, e); _mm256_storeu_ps (y + i + 40, f);
                }
                for (; i + 16 <= pad; i += 16)
                {
                    __m256 a = _mm256_loadu_ps (y + i), b = _mm256_loadu_ps (y + i + 8); const float* q = w + i;
                    for (int j = 0; j < in; ++j, q += pad) { const __m256 v = _mm256_broadcast_ss (x + j); a = _mm256_fmadd_ps (v, _mm256_loadu_ps (q), a); b = _mm256_fmadd_ps (v, _mm256_loadu_ps (q + 8), b); }
                    _mm256_storeu_ps (y + i, a); _mm256_storeu_ps (y + i + 8, b);
                }
                for (; i < pad; i += 8)
                {
                    __m256 a = _mm256_loadu_ps (y + i); const float* q = w + i;
                    for (int j = 0; j < in; ++j, q += pad) a = _mm256_fmadd_ps (_mm256_broadcast_ss (x + j), _mm256_loadu_ps (q), a);
                    _mm256_storeu_ps (y + i, a);
                }
            }
            VN_TARGET static __m256 exp8 (__m256 x)
            {
                x = _mm256_min_ps (_mm256_max_ps (x, _mm256_set1_ps (-87.0f)), _mm256_set1_ps (87.0f));
                const __m256 n = _mm256_round_ps (_mm256_mul_ps (x, _mm256_set1_ps (1.44269504088896341f)), _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);
                x = _mm256_fnmadd_ps (n, _mm256_set1_ps (0.693359375f), x); x = _mm256_fnmadd_ps (n, _mm256_set1_ps (-2.12194440e-4f), x);
                __m256 p = _mm256_set1_ps (1.9875691500e-4f);
                for (float c : { 1.3981999507e-3f, 8.3334519073e-3f, 4.1665795894e-2f, 1.6666665459e-1f, 5.0000001201e-1f, 1.0f, 1.0f }) p = _mm256_fmadd_ps (p, x, _mm256_set1_ps (c));
                return _mm256_mul_ps (p, _mm256_castsi256_ps (_mm256_slli_epi32 (_mm256_add_epi32 (_mm256_cvtps_epi32 (n), _mm256_set1_epi32 (127)), 23)));
            }
            VN_TARGET static __m256 sig (__m256 x) { const __m256 one = _mm256_set1_ps (1.0f); return _mm256_div_ps (one, _mm256_add_ps (one, exp8 (_mm256_sub_ps (_mm256_setzero_ps(), x)))); }
            VN_TARGET static void gruStep (const float* a, const float* b, float* s, int h)
            {
                const __m256 one = _mm256_set1_ps (1.0f), two = _mm256_set1_ps (2.0f);
                for (int i = 0; i < h; i += 8)
                {
                    const __m256 r = sig (_mm256_add_ps (_mm256_loadu_ps (a + i), _mm256_loadu_ps (b + i)));
                    const __m256 z = sig (_mm256_add_ps (_mm256_loadu_ps (a + h + i), _mm256_loadu_ps (b + h + i)));
                    const __m256 t = _mm256_fmadd_ps (r, _mm256_loadu_ps (b + 2 * h + i), _mm256_loadu_ps (a + 2 * h + i));
                    const __m256 n = _mm256_fmsub_ps (two, sig (_mm256_add_ps (t, t)), one);   // tanh x = 2 sig(2x) - 1
                    _mm256_storeu_ps (s + i, _mm256_fmadd_ps (z, _mm256_loadu_ps (s + i), _mm256_mul_ps (_mm256_sub_ps (one, z), n)));
                }
            }
        };
        inline bool hasAvx2()
        {
           #if defined (_MSC_VER)
            static const bool ok = [] { int r[4]; __cpuid (r, 0); if (r[0] < 7) return false; __cpuid (r, 1); const bool f = (r[2] & (1 << 12)) && (r[2] & (1 << 27)) && (r[2] & (1 << 28));
                if (! f || (_xgetbv (0) & 6) != 6) return false; __cpuidex (r, 7, 0); return (r[1] & (1 << 5)) != 0; }();
            return ok;
           #else
            return __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma");
           #endif
        }
       #endif

        /** FFT complessa di 1024 punti per la reale di 2048. */
        struct Fft
        {
            static constexpr int M = fftN / 2; std::array<float, M> cw, sw; std::array<float, M + 1> rc, rs; std::array<uint16_t, M> rev;
            Fft()
            {
                for (int k = 0; k < M; ++k) { cw[(size_t) k] = (float) std::cos (6.283185307179586 * k / M); sw[(size_t) k] = (float) -std::sin (6.283185307179586 * k / M); int r = 0; for (int b = 0; b < 10; ++b) r |= ((k >> b) & 1) << (9 - b); rev[(size_t) k] = (uint16_t) r; }
                for (int k = 0; k <= M; ++k) { rc[(size_t) k] = (float) std::cos (3.141592653589793 * k / M); rs[(size_t) k] = (float) -std::sin (3.141592653589793 * k / M); }
            }
            void run (float* re, float* im) const
            {
                for (int i = 0; i < M; ++i) { const int j = rev[(size_t) i]; if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); } }
                for (int L = 2; L <= M; L <<= 1)
                {
                    const int h = L / 2, st = M / L;
                    float tc[M / 2], ts[M / 2]; for (int k = 0; k < h; ++k) { tc[k] = cw[(size_t) (k * st)]; ts[k] = sw[(size_t) (k * st)]; }
                    for (int i = 0; i < M; i += L)
                    {
                        float *a = re + i, *b = im + i, *c = re + i + h, *d = im + i + h;
                        for (int k = 0; k < h; ++k) { const float tr = c[k] * tc[k] - d[k] * ts[k], ti = c[k] * ts[k] + d[k] * tc[k]; c[k] = a[k] - tr; d[k] = b[k] - ti; a[k] += tr; b[k] += ti; }
                    }
                }
            }
            void forward (const float* x, float* R, float* I) const        // R, I: M + 1
            {
                float a[M], b[M]; for (int i = 0; i < M; ++i) { a[i] = x[2 * i]; b[i] = x[2 * i + 1]; }
                run (a, b);
                for (int k = 0; k <= M; ++k)
                {
                    const int p = k & (M - 1), q = (M - k) & (M - 1);
                    const float er = 0.5f * (a[p] + a[q]), ei = 0.5f * (b[p] - b[q]), Or = 0.5f * (b[p] + b[q]), oi = -0.5f * (a[p] - a[q]);
                    R[k] = er + Or * rc[(size_t) k] - oi * rs[(size_t) k]; I[k] = ei + Or * rs[(size_t) k] + oi * rc[(size_t) k];
                }
            }
            void inverse (const float* R, const float* I, float* x) const   // scala 1/N come numpy
            {
                float a[M], b[M];
                for (int k = 0; k < M; ++k)
                {
                    const int q = M - k; const float i0 = k == 0 ? 0.0f : I[k], iq = q == M ? 0.0f : I[q];
                    const float er = 0.5f * (R[k] + R[q]), ei = 0.5f * (i0 - iq), dr = 0.5f * (R[k] - R[q]), di = 0.5f * (i0 + iq);
                    const float Or = dr * rc[(size_t) k] + di * rs[(size_t) k], oi = di * rc[(size_t) k] - dr * rs[(size_t) k];
                    a[k] = er - oi; b[k] = -(ei + Or);                      // coniugato: inversa con la diretta
                }
                run (a, b); const float g = 1.0f / (float) M;
                for (int i = 0; i < M; ++i) { x[2 * i] = a[i] * g; x[2 * i + 1] = -b[i] * g; }
            }
        };
    }

    /** Pesi pronti per il calcolo: uno per modello, condivisi da tutte le istanze. */
    struct Weights
    {
        using Mat = detail::Mat;
        struct Conv { int k = 0, in = 0, out = 0; std::vector<Mat> m; std::vector<float> b; };
        struct Gru { int in = 0, h = 0; Mat a, u; std::vector<float> ba, bu; };
        struct Lin { Mat m; std::vector<float> b; };
        struct Ln { std::vector<float> g, b; };
        struct Block { Gru ff, fb, t; Lin fl, tl; Ln fn, tn; };
        int nIn, nOut, c1, c2, c3, h; Conv e1p, e1c, e2, e3, d3, d2, d1, k3, k2, k1, out; std::vector<float> a1, a2, a3, g3, g2, g1, pos; std::vector<Block> blocks;
        std::array<int, bands + 1> edge {}; std::array<float, fftN> wa {}; std::array<float, syn> ws {}; detail::Fft fft;

        explicit Weights (const Model& M) : nIn (M.nIn), nOut (M.nOut), c1 (M.c1), c2 (M.c2), c3 (M.c3), h (M.h)
        {
            const uint16_t* p = M.data; const uint16_t* const end = p + M.count;
            auto next = [&] { return p < end ? detail::half (*p++) : 0.0f; };
            auto vec = [&] (std::vector<float>& v, int n) { v.assign ((size_t) detail::up8 (n), 0.0f); for (int i = 0; i < n; ++i) v[(size_t) i] = next(); };
            auto mat = [&] (Mat& m, int in, int o) { m.init (in, o); for (int i = 0; i < o; ++i) for (int j = 0; j < in; ++j) m.w[(size_t) (j * m.pad + i)] = next(); };   // righe = uscite
            auto conv = [&] (Conv& c, int k, int in, int o) { c.k = k; c.in = in; c.out = o; c.m.resize ((size_t) k); for (auto& m : c.m) mat (m, in, o); };
            auto lin = [&] (Lin& l, int in, int o) { mat (l.m, in, o); vec (l.b, o); };
            auto gru = [&] (Gru& g, int in, int hh) { g.in = in; g.h = hh; mat (g.a, in, 3 * hh); mat (g.u, hh, 3 * hh); vec (g.ba, 3 * hh); vec (g.bu, 3 * hh); };
            auto ln = [&] (Ln& l, int n) { vec (l.g, n); vec (l.b, n); };
            conv (e1p, 5, nIn, c1); conv (e1c, 5, nIn, c1); vec (e1c.b, c1); conv (e2, 5, c1, c2); vec (e2.b, c2); conv (e3, 5, c2, c3); vec (e3.b, c3);
            vec (a1, c1); vec (a2, c2); vec (a3, c3); pos.resize ((size_t) (bands / 8 * c3)); for (auto& v : pos) v = next();
            blocks.resize ((size_t) M.blocks);
            for (auto& b : blocks) { gru (b.ff, c3, h / 2); gru (b.fb, c3, h / 2); lin (b.fl, h, c3); ln (b.fn, c3); gru (b.t, c3, h); lin (b.tl, h, c3); ln (b.tn, c3); }
            conv (d3, 6, c3, c2); vec (d3.b, c2); conv (d2, 6, c2, c1); vec (d2.b, c1); conv (d1, 6, c1, 16); vec (d1.b, 16);
            conv (k3, 1, c3, c3); vec (k3.b, c3); conv (k2, 1, c2, c2); vec (k2.b, c2); conv (k1, 1, c1, c1); vec (k1.b, c1);
            vec (g3, c2); vec (g2, c1); vec (g1, 16); conv (out, 1, 16, nOut); vec (out.b, nOut);
            complete = p == end;
            // bande: 96 da un bin, 48 da due, 48 larghe fino a 24 kHz
            for (int i = 0; i < 96; ++i) edge[(size_t) i] = i;
            for (int i = 0; i < 48; ++i) edge[(size_t) (96 + i)] = 96 + 2 * i;
            edge[144] = 192; const double g = std::pow (1025.0 / 192.0, 1.0 / 48.0);
            for (int i = 1; i <= 48; ++i) edge[(size_t) (144 + i)] = std::max (edge[(size_t) (143 + i)] + 2, (int) std::nearbyint (192.0 * std::pow (g, i)));
            if (edge[bands] > bins) { edge[bands] = bins; for (int k = bands; k > 144 && edge[(size_t) k - 1] > edge[(size_t) k] - 2; --k) edge[(size_t) k - 1] = edge[(size_t) k] - 2; }
            edge[bands] = bins;
            const int rise = fftN - hop; const double hp = 1.5707963267948966;
            for (int i = 0; i < rise; ++i) wa[(size_t) i] = (float) std::sin (hp * (i + 0.5) / rise);
            for (int i = 0; i < hop; ++i) wa[(size_t) (rise + i)] = (float) std::cos (hp * (i + 0.5) / hop);
            for (int i = 0; i < syn; ++i) { const double s = std::sin (2.0 * hp * (i + 0.5) / syn); ws[(size_t) i] = (float) (s * s / std::max (1.0e-4, (double) wa[(size_t) (fftN - syn + i)])); }
        }
        bool complete = false;
    };

    //==============================================================================
    /** La rete con il suo stato: caratteristiche di un passo dentro, numeri per banda fuori (8 per banda, usati i primi nOut). */
    class Net
    {
    public:
        explicit Net (std::shared_ptr<const Weights> w) : W (std::move (w)), nIn (W->nIn)
        {
            const auto& q = *W; const int F = bands / 8;
            feat.assign ((size_t) (bands * nIn), 0.0f); prev = feat; x1.assign ((size_t) (bands / 2 * q.c1), 0.0f); x2.assign ((size_t) (bands / 4 * q.c2), 0.0f); x3.assign ((size_t) (F * q.c3), 0.0f);
            z = x3; y3 = x2; y2 = x1; y1.assign ((size_t) (bands * 16), 0.0f); tmp.assign ((size_t) (F * q.c3), 0.0f); mask.assign ((size_t) bands * 8, 0.0f);
            hF.assign ((size_t) (F * q.h), 0.0f); state.assign (q.blocks.size(), std::vector<float> ((size_t) (F * q.h), 0.0f)); gw = 3 * q.h + 8; gb.assign ((size_t) gw, 0.0f); gA.assign ((size_t) (F * gw), 0.0f); gB = gA;
           #if VN_AVX2
            avx = detail::hasAvx2();
           #endif
        }
        void reset() { std::fill (prev.begin(), prev.end(), 0.0f); std::fill (feat.begin(), feat.end(), 0.0f); for (auto& s : state) std::fill (s.begin(), s.end(), 0.0f); lev = levW = 0.0; }
        const Weights& weights() const { return *W; }

        /** Un passo: spettro della voce e compiti (rumore, riverbero, timbro). Il risultato resta in out(). */
        void step (const float* Xr, const float* Xi, const float* task)
        {
            features (Xr, Xi, task);
           #if VN_AVX2
            if (avx) run<detail::Avx2>(); else
           #endif
            run<detail::Base>();
        }
        const float* out (int band) const { return mask.data() + band * 8; }
        /** Livello medio della voce (ampiezza): scala delle bande generate. */
        float level() const { return 1.0f / gainIn; }
        /** Livello di banda visto dalla rete, dB relativi alla media (per il disegno). */
        float power (int band) const { return P[band]; }

    private:
        void features (const float* Xr, const float* Xi, const float* task)
        {
            std::swap (feat, prev); double m = 0.0;
            for (int b = 0; b < bands; ++b) { const int a = W->edge[(size_t) b], z1 = W->edge[(size_t) b + 1]; float s = 0.0f; for (int k = a; k < z1; ++k) s += Xr[k] * Xr[k] + Xi[k] * Xi[k]; P[b] = s / (float) (z1 - a); m += P[b]; }
            m /= bands; lev = 0.995 * lev + 0.005 * m; levW = 0.995 * levW + 0.005;
            const float g2 = (float) (1.0 / (lev / levW + 1.0e-9)), g = std::sqrt (g2); gainIn = g;
            for (int b = 0; b < bands; ++b)
            {
                float* f = feat.data() + b * nIn; f[0] = std::log10 (P[b] * g2 + 1.0e-6f) * 0.5f + 0.5f;
                if (b < loBands) { const int k = W->edge[(size_t) b]; const float r = Xr[k] * g, i = Xi[k] * g, c = std::pow (std::sqrt (r * r + i * i) + 1.0e-6f, -0.7f); f[1] = r * c; f[2] = i * c; } else f[1] = f[2] = 0.0f;
                f[3] = task[0]; f[4] = task[1]; f[5] = -1.0f + 2.0f * (float) b / (float) (bands - 1); if (nIn > 6) f[6] = task[2];
            }
        }
        static void prelu (float* x, int F, int C, const std::vector<float>& a) { for (int f = 0; f < F; ++f, x += C) for (int c = 0; c < C; ++c) x[c] = x[c] < 0.0f ? x[c] * a[(size_t) c] : x[c]; }
        static void bias (float* y, int F, int C, const std::vector<float>& b) { for (int f = 0; f < F; ++f, y += C) for (int c = 0; c < C; ++c) y[c] = b[(size_t) c]; }
        template <class S> static void down (const Weights::Conv& w, const float* x, int F, float* y)      // nucleo 5, passo 2
        { for (int k = 0; k < 5; ++k) { const int a = k < 2 ? 1 : 0, z = k > 3 ? F / 2 - 1 : F / 2; S::mulAddRows (w.m[(size_t) k], z - a, x + (2 * a + k - 2) * w.in, 2 * w.in, y + a * w.out, w.out); } }
        template <class S> static void up (const Weights::Conv& w, const float* x, int F, float* y)        // trasposta, nucleo 6, passo 2
        { for (int k = 6; --k >= 0;) { const int a = k < 2 ? 1 : 0, z = k > 3 ? F - 1 : F; S::mulAddRows (w.m[(size_t) k], z - a, x + a * w.in, w.in, y + (2 * a + k - 2) * w.out, 2 * w.out); } }   // k al contrario: ogni uscita somma prima gli ingressi piu' bassi, come una riga per volta
        template <class S> static void skip (const Weights::Conv& w, const float* x, int F, float* y)       // y += K x + b
        { for (int f = 0; f < F; ++f) { float* o = y + f * w.out; for (int c = 0; c < w.out; ++c) o[c] += w.b[(size_t) c]; } S::mulAddRows (w.m[0], F, x, w.in, y, w.out); }
        /** Wx + b di tutte le righe insieme: non dipende dallo stato. */
        template <class S> void gruIn (const Weights::Gru& g, const float* x, int F)
        { for (int f = 0; f < F; ++f) std::copy (g.ba.begin(), g.ba.end(), gA.begin() + f * gw); S::mulAddRows (g.a, F, x, g.in, gA.data(), gw); }
        template <class S> void gruStep (const Weights::Gru& g, const float* a, float* s)
        { std::copy (g.bu.begin(), g.bu.end(), gb.begin()); S::mulAdd (g.u.w.data(), g.u.pad, g.h, s, gb.data()); S::gruStep (a, gb.data(), s, g.h); }
        static void norm (const Weights::Ln& l, const float* x, int C, float* y)
        { float m = 0.0f, v = 0.0f; for (int c = 0; c < C; ++c) m += x[c]; m /= (float) C; for (int c = 0; c < C; ++c) v += (x[c] - m) * (x[c] - m); const float k = 1.0f / std::sqrt (v / (float) C + 1.0e-5f); for (int c = 0; c < C; ++c) y[c] = (x[c] - m) * k * l.g[(size_t) c] + l.b[(size_t) c]; }

        template <class S> void run()
        {
            const auto& q = *W; const int F = bands / 8, C = q.c3, H = q.h, h2 = H / 2;
            bias (x1.data(), bands / 2, q.c1, q.e1c.b); down<S> (q.e1p, prev.data(), bands, x1.data()); down<S> (q.e1c, feat.data(), bands, x1.data()); prelu (x1.data(), bands / 2, q.c1, q.a1);
            bias (x2.data(), bands / 4, q.c2, q.e2.b); down<S> (q.e2, x1.data(), bands / 2, x2.data()); prelu (x2.data(), bands / 4, q.c2, q.a2);
            bias (x3.data(), F, C, q.e3.b); down<S> (q.e3, x2.data(), bands / 4, x3.data()); prelu (x3.data(), F, C, q.a3);
            for (int i = 0; i < F * C; ++i) z[(size_t) i] = x3[(size_t) i] + q.pos[(size_t) i];
            for (size_t b = 0; b < q.blocks.size(); ++b)
            {
                const auto& k = q.blocks[b]; float *nz = tmp.data(), s[256] {};
                for (int f = 0; f < F; ++f) norm (k.fn, z.data() + f * C, C, nz + f * C);
                gruIn<S> (k.ff, nz, F); for (int f = 0; f < F; ++f) { gruStep<S> (k.ff, gA.data() + f * gw, s); std::copy (s, s + h2, hF.data() + f * H); }
                std::fill (s, s + h2, 0.0f);
                gruIn<S> (k.fb, nz, F); for (int f = F; --f >= 0;) { gruStep<S> (k.fb, gA.data() + f * gw, s); std::copy (s, s + h2, hF.data() + f * H + h2); }
                for (int f = 0; f < F; ++f) { float* o = z.data() + f * C; for (int c = 0; c < C; ++c) o[c] += k.fl.b[(size_t) c]; } S::mulAddRows (k.fl.m, F, hF.data(), H, z.data(), C);
                // nel tempo ogni riga ha il suo stato: anche Uh si fa per tutte insieme
                for (int f = 0; f < F; ++f) { norm (k.tn, z.data() + f * C, C, nz + f * C); std::copy (k.t.bu.begin(), k.t.bu.end(), gB.begin() + f * gw); }
                gruIn<S> (k.t, nz, F); S::mulAddRows (k.t.u, F, state[b].data(), H, gB.data(), gw);
                for (int f = 0; f < F; ++f) { S::gruStep (gA.data() + f * gw, gB.data() + f * gw, state[b].data() + f * H, H); float* o = z.data() + f * C; for (int c = 0; c < C; ++c) o[c] += k.tl.b[(size_t) c]; }
                S::mulAddRows (k.tl.m, F, state[b].data(), H, z.data(), C);
            }
            skip<S> (q.k3, x3.data(), F, z.data());
            bias (y3.data(), 2 * F, q.c2, q.d3.b); up<S> (q.d3, z.data(), F, y3.data()); prelu (y3.data(), 2 * F, q.c2, q.g3); skip<S> (q.k2, x2.data(), 2 * F, y3.data());
            bias (y2.data(), 4 * F, q.c1, q.d2.b); up<S> (q.d2, y3.data(), 2 * F, y2.data()); prelu (y2.data(), 4 * F, q.c1, q.g2); skip<S> (q.k1, x1.data(), 4 * F, y2.data());
            bias (y1.data(), bands, 16, q.d1.b); up<S> (q.d1, y2.data(), 4 * F, y1.data()); prelu (y1.data(), bands, 16, q.g1);
            for (int f = 0; f < bands; ++f) { float* o = mask.data() + f * 8; std::copy (q.out.b.begin(), q.out.b.begin() + 8, o); }
            S::mulAddRows (q.out.m[0], bands, y1.data(), 16, mask.data(), 8);
        }

        std::shared_ptr<const Weights> W; int nIn;
        std::vector<float> feat, prev, x1, x2, x3, z, y3, y2, y1, tmp, mask, hF, gb, gA, gB; std::vector<std::vector<float>> state; int gw = 0;   // gA, gB: una riga di gw valori per banda
        double lev = 0.0, levW = 0.0; float P[bands] {}, gainIn = 1.0f; bool avx = false;
    };

    /** Finestre, trasformate e somma: comune ai due usi della rete. Due lati, una sola rete sulla somma. */
    struct Frames
    {
        std::array<float, fftN> in[2] {}; std::array<float, syn> ola[2] {};
        void reset() { for (int c = 0; c < 2; ++c) { in[c].fill (0.0f); ola[c].fill (0.0f); } }
        void push (int c, const float* x) { std::memmove (in[c].data(), in[c].data() + hop, sizeof (float) * (fftN - hop)); std::memcpy (in[c].data() + fftN - hop, x, sizeof (float) * hop); }
        void spectrum (const Weights& W, int c, float* R, float* I) const { float b[fftN]; for (int i = 0; i < fftN; ++i) b[i] = in[c][(size_t) i] * W.wa[(size_t) i]; W.fft.forward (b, R, I); }
        void add (const Weights& W, int c, const float* R, const float* I) { float b[fftN]; W.fft.inverse (R, I, b); for (int i = 0; i < syn; ++i) ola[c][(size_t) i] += b[fftN - syn + i] * W.ws[(size_t) i]; }
        void pull (int c, float* y) { std::memcpy (y, ola[c].data(), sizeof (float) * hop); std::memmove (ola[c].data(), ola[c].data() + hop, sizeof (float) * (syn - hop)); std::fill (ola[c].begin() + syn - hop, ola[c].end(), 0.0f); }
    };

    //==============================================================================
    /** Pulizia: 240 campioni dentro e 240 fuori per lato; ritardo totale 480 campioni a 48 kHz (blocco compreso). */
    class Cleaner
    {
    public:
        explicit Cleaner (std::shared_ptr<const Weights> w) : net (std::move (w)) { std::fill (std::begin (amount), std::end (amount), 1.0f); reset(); }
        void reset() { fr.reset(); net.reset(); idle = 0; std::fill (std::begin (gainNow), std::end (gainNow), 1.0f); }
        float task[3] { 1.0f, 1.0f, 0.0f };   // rumore, riverbero (0 o 1)
        float amount[bands];                  // quanto per banda: 1 = tutto
        float floorGain = 0.0f;               // attenuazione massima (ampiezza)
        float gainNow[bands] {};              // guadagno applicato per banda, per il disegno
        static constexpr int delay() { return syn - hop; }

        /** xr = nullptr: un lato solo. same: i due lati sono uguali, si calcola il sinistro. */
        void process (const float* xl, const float* xr, float* yl, float* yr, bool same)
        {
            const auto& W = net.weights(); const int nc = xr != nullptr && ! same ? 2 : 1;
            fr.push (0, xl); fr.push (1, xr != nullptr ? xr : xl);
            float e = 0.0f; for (int i = 0; i < hop; ++i) e += xl[i] * xl[i] + (xr != nullptr ? xr[i] * xr[i] : 0.0f);
            if (! (e < 1.0e10f)) { reset(); std::fill (yl, yl + hop, 0.0f); if (yr != nullptr) std::fill (yr, yr + hop, 0.0f); return; }
            idle = e < 1.0e-12f ? std::min (idle + 1, 100000) : 0;
            if (idle < 210)                      // dopo un secondo di silenzio vero non si calcola piu'
            {
                for (int c = 0; c < nc; ++c) fr.spectrum (W, c, R[c], I[c]);
                const float *r = R[0], *i = I[0];
                if (nc == 2) { for (int k = 0; k < bins; ++k) { mr[k] = 0.5f * (R[0][k] + R[1][k]); mi[k] = 0.5f * (I[0][k] + I[1][k]); } r = mr; i = mi; }
                net.step (r, i, task); apply (nc);
                for (int c = 0; c < nc; ++c) fr.add (W, c, R[c], I[c]);
            }
            else if (idle == 210) net.reset();
            fr.pull (0, yl); if (nc == 2) fr.pull (1, yr); else { std::copy (fr.ola[0].begin(), fr.ola[0].end(), fr.ola[1].begin()); if (yr != nullptr) std::copy (yl, yl + hop, yr); }
        }

    private:
        void apply (int nc)
        {
            const auto& W = net.weights(); bool bad = false;
            for (int b = 0; b < bands; ++b)
            {
                const float* o = net.out (b); const float r = o[0] + 1.0f, i = o[1], mg = std::sqrt (r * r + i * i + 1.0e-8f), t = std::tanh (mg) * 1.32f; float q = t / mg, a = r * q, c = i * q, gn = t;
                if (! (gn < 2.0f)) { a = gn = 1.0f; c = 0.0f; bad = true; }
                if (amount[b] < 1.0f) { a = 1.0f + amount[b] * (a - 1.0f); c *= amount[b]; gn = std::sqrt (a * a + c * c); }
                if (gn < floorGain) { if (gn > 1.0e-4f) { a *= floorGain / gn; c *= floorGain / gn; } else { a = floorGain; c = 0.0f; } gn = floorGain; }
                gainNow[b] = gn;
                for (int s = 0; s < nc; ++s) for (int k = W.edge[(size_t) b]; k < W.edge[(size_t) b + 1]; ++k) { const float x = R[s][k], y = I[s][k]; R[s][k] = x * a - y * c; I[s][k] = x * c + y * a; }
            }
            if (bad) net.reset();
        }
        Net net; Frames fr; int idle = 0; float R[2][bins + 7] {}, I[2][bins + 7] {}, mr[bins + 7] {}, mi[bins + 7] {};
    };

    //==============================================================================
    /** Restauro: pulisce, corregge il timbro e genera le bande mancanti. Guarda 20 ms avanti: ritardo totale 1440 campioni. */
    class Restorer
    {
    public:
        static constexpr int ahead = 4;
        explicit Restorer (std::shared_ptr<const Weights> w) : net (std::move (w))
        {
            for (int b = 0; b < bands; ++b) clean[b] = tone[b] = make[b] = 1.0f;
            for (int k = 0; k < bins; ++k) wet[k] = 1.0f;
            reset();
        }
        void reset()
        {
            fr.reset(); net.reset(); nz.fill (0.0f); idle = 0; seed = 0x2545f491u; at = 0; std::memset (Xr, 0, sizeof (Xr)); std::memset (Xi, 0, sizeof (Xi));
            for (int b = 0; b < bands; ++b) { powIn[b] = powVoice[b] = powMade[b] = powClean[b] = 0.0f; }
        }
        static constexpr int delay() { return syn - hop + ahead * hop; }
        float task[3] { 1.0f, 1.0f, 1.0f };                   // rumore, riverbero, timbro da studio
        float clean[bands], tone[bands], make[bands];         // quanto per banda: pulizia, correzione del timbro, generazione
        float wet[bins + 7] {};                               // mix per bin tra originale e restaurato
        float powIn[bands] {}, powVoice[bands] {}, powMade[bands] {}, powClean[bands] {};   // powClean = dopo la pulizia, prima del timbro. potenza per banda dell'ultimo passo: ingresso, voce tenuta, voce generata

        void process (const float* xl, const float* xr, float* yl, float* yr, bool same)
        {
            const auto& W = net.weights(); const int nc = xr != nullptr && ! same ? 2 : 1;
            fr.push (0, xl); fr.push (1, xr != nullptr ? xr : xl);
            float e = 0.0f; for (int i = 0; i < hop; ++i) e += xl[i] * xl[i] + (xr != nullptr ? xr[i] * xr[i] : 0.0f);
            if (! (e < 1.0e10f)) { reset(); std::fill (yl, yl + hop, 0.0f); if (yr != nullptr) std::fill (yr, yr + hop, 0.0f); return; }
            idle = e < 1.0e-12f ? std::min (idle + 1, 100000) : 0;
            if (idle < 210)
            {
                at = (at + 1) % (ahead + 1); const int old = (at + 1) % (ahead + 1);
                for (int c = 0; c < 2; ++c) { if (c < nc) fr.spectrum (W, c, Xr[at][c], Xi[at][c]); else { std::memcpy (Xr[at][1], Xr[at][0], sizeof (Xr[at][0])); std::memcpy (Xi[at][1], Xi[at][0], sizeof (Xi[at][0])); } }
                const float *r = Xr[at][0], *i = Xi[at][0];
                if (nc == 2) { for (int k = 0; k < bins; ++k) { Sr[0][k] = 0.5f * (Xr[at][0][k] + Xr[at][1][k]); Si[0][k] = 0.5f * (Xi[at][0][k] + Xi[at][1][k]); } r = Sr[0]; i = Si[0]; }
                net.step (r, i, task);
                shape (old);
                for (int c = 0; c < nc; ++c) fr.add (W, c, Sr[c], Si[c]);
            }
            else if (idle == 210) reset();
            fr.pull (0, yl); if (nc == 2) fr.pull (1, yr); else { fr.ola[1] = fr.ola[0]; if (yr != nullptr) std::copy (yl, yl + hop, yr); }
        }

    private:
        /** Potenza locale unitaria su +-w bin: resta il pettine delle armoniche, sparisce la pendenza. */
        static void whiten (float* R, float* I, int w)
        {
            double c[bins + 1]; c[0] = 0.0; for (int k = 0; k < bins; ++k) c[k + 1] = c[k] + (double) R[k] * R[k] + (double) I[k] * I[k];
            for (int k = 2; k < bins; ++k) { const double m = (c[std::min (bins, k + w + 1)] - c[std::max (0, k - w)]) / (2 * w + 1); const float g = (float) (1.0 / std::sqrt (std::max (m, 1.0e-14))); R[k] *= g; I[k] *= g; }
            R[0] = R[1] = I[0] = I[1] = 0.0f;
        }
        void shape (int old)
        {
            const auto& W = net.weights(); bool bad = false; float mr[bins], mi[bins], g1[bands], g2[bands], ie[bands];
            for (int b = 0; b < bands; ++b)
            {
                const float* o = net.out (b); const float r = o[0] + 1.0f, i = o[1], mg = std::sqrt (r * r + i * i + 1.0e-8f), q = std::tanh (mg) * 1.32f / mg, a = clean[b];
                const float eq = std::pow (10.0f, 1.4f * std::tanh (o[2]) * tone[b]), lv = net.level() * make[b];
                float x = (1.0f + a * (r * q - 1.0f)) * eq, y = a * i * q * eq; ie[b] = 1.0f / (eq * eq); g1[b] = lv * std::pow (10.0f, -2.4f + 2.2f * std::tanh (o[3])); g2[b] = lv * std::pow (10.0f, -2.4f + 2.2f * std::tanh (o[4]));
                if (! std::isfinite (x + y + g1[b] + g2[b])) { x = 1.0f; y = g1[b] = g2[b] = 0.0f; bad = true; }
                for (int k = W.edge[(size_t) b]; k < W.edge[(size_t) b + 1]; ++k) { mr[k] = x; mi[k] = y; }
            }
            for (int c = 0; c < 2; ++c) for (int k = 0; k < bins; ++k) { const float x = Xr[old][c][k], y = Xi[old][c][k]; Sr[c][k] = x * mr[k] - y * mi[k]; Si[c][k] = x * mi[k] + y * mr[k]; }
            // eccitazione 1: voce pulita raddrizzata, cioe' le sue armoniche estese in basso e in alto
            float Er[bins], Ei[bins], Nr[bins], Ni[bins], t[fftN];
            for (int k = 0; k < bins; ++k) { Er[k] = 0.5f * (Sr[0][k] + Sr[1][k]); Ei[k] = 0.5f * (Si[0][k] + Si[1][k]); }
            W.fft.inverse (Er, Ei, t); for (float& v : t) v = std::sqrt (v * v + 1.0e-12f);
            W.fft.forward (t, Er, Ei); whiten (Er, Ei, 12);
            // eccitazione 2: rumore bianco, per il soffio e le consonanti
            std::memmove (nz.data(), nz.data() + hop, sizeof (float) * (fftN - hop));
            for (int i = fftN - hop; i < fftN; ++i) { float s = 0.0f; for (int j = 0; j < 4; ++j) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; s += (float) (int32_t) seed * 4.656612873e-10f; } nz[(size_t) i] = s * 0.8660254f; }
            for (int i = 0; i < fftN; ++i) t[i] = nz[(size_t) i] * W.wa[(size_t) i];
            W.fft.forward (t, Nr, Ni); whiten (Nr, Ni, 24);
            for (int b = 0; b < bands; ++b)
            {
                float pi = 0.0f, pv = 0.0f, pm = 0.0f; const int a = W.edge[(size_t) b], z = W.edge[(size_t) b + 1];
                for (int k = a; k < z; ++k)
                {
                    const float gr = Er[k] * g1[b] + Nr[k] * g2[b], gi = Ei[k] * g1[b] + Ni[k] * g2[b], w = wet[k];
                    pi += Xr[old][0][k] * Xr[old][0][k] + Xi[old][0][k] * Xi[old][0][k]; pv += Sr[0][k] * Sr[0][k] + Si[0][k] * Si[0][k]; pm += gr * gr + gi * gi;
                    for (int c = 0; c < 2; ++c) { const float xr = Xr[old][c][k], xi = Xi[old][c][k]; Sr[c][k] = xr + w * (Sr[c][k] + gr - xr); Si[c][k] = xi + w * (Si[c][k] + gi - xi); }
                }
                const float n = 1.0f / (float) (z - a); powIn[b] = pi * n; powVoice[b] = pv * n; powMade[b] = pm * n; powClean[b] = powVoice[b] * ie[b];
            }
            if (bad) net.reset();
        }
        Net net; Frames fr; std::array<float, fftN> nz {}; int idle = 0, at = 0; uint32_t seed = 1;
        float Xr[ahead + 1][2][bins + 7] {}, Xi[ahead + 1][2][bins + 7] {}, Sr[2][bins + 7] {}, Si[2][bins + 7] {};
    };
}
