#pragma once
// Colore retro: colore "lo-fi" a moduli in serie (Rumore, Oscillazione, Distorsione, Digitale, Spazio, Perdita, Eco)
// con sezione master (Cut, Tono, Compressione, Larghezze, guadagni) e soft-clipper cubico sempre attivo.
// Formule e tabelle ricavate dalle misure di un effetto lo-fi commerciale (render offline a 48 kHz). Nei commenti:
//   [A] misurato con precisione, [B] misurato con modello approssimato, [C] stimato (non misurato).
// Ordine del segnale: In Gain -> In Width -> (Rumore pre) -> Oscillazione -> Distorsione -> Digitale -> Spazio ->
// Perdita -> Eco -> EQ master (Cut + Tono) -> Compressione -> (Rumore post) -> soft-clipper -> Out Width -> Out Gain
// -> latenza fissa (64 campioni + passa-tutto misurato).
// Le parti casuali (rumore, flux, usura, dropout) usano generatori deterministici: stesso seme, stesso risultato.
// Valori iniziali = preset "Color Film" dell'originale. Nessuna allocazione in processFx (tutto in prepareToPlay).
// Incluso da AuditionEffects.h (dopo AutoVocoder.h, stesso namespace e stessa base EffectBase).

namespace AuditionFx
{
    namespace RetroDsp
    {
        /** [A] Passa-basso di 1 ordine "matched" (polo in e^(-2 pi f/fs), nessuno zero a Nyquist): a 20 kHz scende
            dolcemente come nell'originale invece di andare a zero come la versione bilineare. */
        inline Biquad lowPass1m (double sr, double f)
        {
            const double a = std::exp (-MathConstants<double>::twoPi * f / sr);
            return { 1.0 - a, 0.0, 0.0, -a, 0.0 };
        }
        constexpr float twoPi = 6.283185307179586f;

        /** [A] Mensola sugli acuti del Digitale (guadagno in continua ~1, -3,78 dB a Nyquist), coefficienti misurati a
            48 kHz (errore -77,7 dB). A frequenze diverse poli e zeri sono riportati con la trasformazione "matched"
            z' = z^(48000/fs) e il guadagno in continua resta quello misurato [B]. Da chiamare fuori dal thread audio. */
        inline Biquad digitalShelf (double sr)
        {
            static const double b[3] = { 0.794843, 0.028277, 0.000654 }, a[3] = { 1.0, -0.183271, 0.009002 };
            if (std::abs (sr - 48000.0) < 0.5) return { b[0], b[1], b[2], a[1], a[2] };
            const double k = 48000.0 / sr;
            // radici di c0 z^2 + c1 z + c2 (qui coppie coniugate), riportate a fs: 1 + o1 z^-1 + o2 z^-2
            auto mapPair = [k] (double c0, double c1, double c2, double& o1, double& o2)
            {
                const std::complex<double> disc = std::sqrt (std::complex<double> (c1 * c1 - 4.0 * c0 * c2, 0.0));
                const std::complex<double> r1 = std::pow ((-c1 + disc) / (2.0 * c0), k), r2 = std::pow ((-c1 - disc) / (2.0 * c0), k);
                o1 = -(r1 + r2).real(); o2 = (r1 * r2).real();
            };
            double z1, z2, p1, p2;
            mapPair (b[0], b[1], b[2], z1, z2);
            mapPair (a[0], a[1], a[2], p1, p2);
            const double dc48 = (b[0] + b[1] + b[2]) / (a[0] + a[1] + a[2]);
            const double g = dc48 * (1.0 + p1 + p2) / (1.0 + z1 + z2);
            return { g, g * z1, g * z2, p1, p2 };
        }

        /** [A] Due sezioni identiche di 1 ordine (bilineari) in serie a f, come un unico biquad: -6,02 dB a f. */
        inline Biquad onePoleSquared (double sr, double f, bool high)
        {
            const Biquad s = Biquad::pass1 (sr, f, high);   // (b0 + b1 z^-1) / (1 + a1 z^-1)
            return { s.b0 * s.b0, 2.0 * s.b0 * s.b1, s.b1 * s.b1, 2.0 * s.a1, s.a1 * s.a1 };
        }

        /** Riporta un kernel FIR misurato a 48 kHz alla frequenza fs: interpolazione sinc a banda limitata
            (min (24 kHz, fs/2)) con finestra di Hann larga +-6 campioni a 48 kHz, guadagno in continua conservato.
            pre = anticipo in campioni (il kernel ottenuto e' ritardato di pre: chi lo usa accorcia il ritardo di pre).
            A 48 kHz copia esatta con pre = 0 [A]; altrove [B]. Da chiamare in prepareToPlay. Restituisce le prese. */
        template <size_t N, size_t M>
        inline int resampleKernel (const float (&k48)[N], double sr, float (&out)[M], int& pre)
        {
            for (auto& v : out) v = 0.0f;
            if (std::abs (sr - 48000.0) < 0.5 || N > M)
            {
                pre = 0;
                for (size_t i = 0; i < jmin (N, M); ++i) out[i] = k48[i];
                return (int) jmin (N, M);
            }
            const double pi = MathConstants<double>::pi, r = sr / 48000.0, B = jmin (24000.0, 0.5 * sr), W = 6.0;
            pre = (int) std::ceil (W * r);
            const int len = jmin ((int) M, pre + (int) std::ceil (((double) N - 1.0 + W) * r) + 1);
            double sumIn = 0.0, sumOut = 0.0;
            for (size_t k = 0; k < N; ++k) sumIn += k48[k];
            for (int m = 0; m < len; ++m)
            {
                double acc = 0.0;
                for (size_t k = 0; k < N; ++k)
                {
                    const double u = (double) (m - pre) / r - (double) k;   // distanza in campioni a 48 kHz
                    if (std::abs (u) >= W) continue;
                    const double xs = 2.0 * B / 48000.0 * u;
                    const double s = std::abs (xs) < 1.0e-9 ? 1.0 : std::sin (pi * xs) / (pi * xs);
                    acc += (double) k48[k] * s * (0.5 + 0.5 * std::cos (pi * u / W));
                }
                out[m] = (float) (acc * 2.0 * B / sr);
                sumOut += out[m];
            }
            if (std::abs (sumOut) > 1.0e-9)
                for (int m = 0; m < len; ++m) out[m] = (float) (out[m] * sumIn / sumOut);
            return len;
        }

        /** Storia corta per un FIR (scrittura doppia: lettura contigua senza modulo). */
        struct FirHist
        {
            static constexpr int kMax = 128;
            float h[2 * kMax] {};
            int pos = 0;
            void clear() noexcept { for (auto& v : h) v = 0.0f; pos = 0; }
            bool finite() const noexcept { return std::isfinite (h[pos]); }
            inline void push (float v) noexcept { pos = (pos + 1) & (kMax - 1); h[pos] = h[pos + kMax] = v; }
            /** Inserisce v e restituisce sum k[j] * (campione di j passi fa). */
            inline float process (float v, const float* k, int len) noexcept
            {
                push (v);
                const float* p = h + pos + kMax;
                float acc = 0.0f;
                for (int j = 0; j < len; ++j) acc += k[j] * p[-j];
                return acc;
            }
        };

        /** [C] Limitatore del loop dell'eco: identita' fino a |u| = 1, poi curva morbida verso 2 (derivata continua).
            Serve solo a tenere limitata l'auto-oscillazione oltre il 100 % di ripetizioni (sotto 0 dBFS e' trasparente). */
        inline float loopLimit (float u) noexcept
        {
            const float a = std::abs (u);
            if (a <= 1.0f) return u;
            const float e = a - 1.0f;
            return std::copysign (1.0f + e / (1.0f + e), u);
        }

        /** Generatore pseudo-casuale deterministico (xorshift64*), seme passato per splitmix64. */
        struct Rng
        {
            uint64 s = 0x9E3779B97F4A7C15ull;
            void seed (uint64 v) noexcept
            {
                uint64 z = v + 0x9E3779B97F4A7C15ull;
                z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
                z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
                s = (z ^ (z >> 31)) | 1ull;
            }
            inline uint64 next() noexcept { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ull; }
            inline float uni() noexcept   { return (float) (next() >> 40) * (1.0f / 16777216.0f); }   // [0, 1)
            inline float bi() noexcept    { return uni() * 2.0f - 1.0f; }                             // [-1, 1)
            inline float gauss() noexcept { return (uni() + uni() + uni() + uni() - 2.0f) * 1.7320508f; }   // ~N(0,1)
        };

        /** Valore casuale lento: punti casuali a "inc" punti per campione, interpolati (Catmull-Rom). */
        struct SmoothRand
        {
            static constexpr float invStd = 2.0f;   // l'uscita ha deviazione standard circa 0,5: * invStd ~ N(0,1)
            float p0 = 0.0f, p1 = 0.0f, p2 = 0.0f, p3 = 0.0f;
            double ph = 0.0;
            void reset (Rng& r) noexcept { p0 = r.bi(); p1 = r.bi(); p2 = r.bi(); p3 = r.bi(); ph = (double) r.uni(); }
            inline float next (Rng& r, double inc) noexcept
            {
                ph += inc;
                while (ph >= 1.0) { ph -= 1.0; p0 = p1; p1 = p2; p2 = p3; p3 = r.bi(); }
                const float t = (float) ph;
                return 0.5f * (2.0f * p1 + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t
                               + (3.0f * (p1 - p2) + p3 - p0) * t * t * t);
            }
        };

        /** Interpolazione lineare su tabella (x crescenti), valori fuori tabella tenuti agli estremi. */
        template <size_t N>
        inline float table (const float (&xs)[N], const float (&ys)[N], float x) noexcept
        {
            if (x <= xs[0]) return ys[0];
            for (size_t k = 1; k < N; ++k)
                if (x <= xs[k]) return ys[k - 1] + (ys[k] - ys[k - 1]) * (x - xs[k - 1]) / (xs[k] - xs[k - 1]);
            return ys[N - 1];
        }

        /** Linea di ritardo circolare (dimensione potenza di 2, preparata fuori dal thread audio). */
        struct Ring
        {
            std::vector<float> buf;
            int mask = 0, w = 0;
            void prepare (int minSize)
            {
                int s = 16;
                while (s < minSize) s <<= 1;
                buf.assign ((size_t) s, 0.0f);
                mask = s - 1; w = 0;
            }
            void clear() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
            int size() const noexcept { return mask + 1; }
            inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
            /** Campione scritto d campioni fa (d = 0: l'ultimo scritto). */
            inline float at (int d) const noexcept { return buf[(size_t) ((w - 1 - d) & mask)]; }
            /** Lettura frazionaria (Hermite a 4 punti), d in campioni (almeno 1). */
            inline float read (double d) const noexcept
            {
                d = jlimit (1.0, (double) (mask - 4), d);
                const int i = (int) d;
                const float f = (float) (d - (double) i);
                const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
                const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                return ((c3 * f + c2) * f + c1) * f + x0;
            }
        };

        /** Passa-tutto di Schroeder (diffusione del riverbero). */
        struct Allpass
        {
            Ring r; int len = 8; float g = 0.65f;
            inline float process (float x) noexcept
            {
                const float d = r.at (len - 1);
                const float v = x + g * d;
                r.push (v);
                return d - g * v;
            }
        };

        /** Valore levigato con un polo (k = frazione per campione). */
        struct Smooth
        {
            float now = 0.0f, target = 0.0f;
            void jump() noexcept { now = target; }
            inline float next (float k) noexcept { now += (target - now) * k; return now; }
        };

        /** Filtro stereo con i coefficienti fuori: cosi' tutti i filtri seguono lo stesso scivolo dei comandi. */
        struct FiltState
        {
            double s1[2] {}, s2[2] {};
            void reset() noexcept { s1[0] = s1[1] = s2[0] = s2[1] = 0.0; }
            void sanitize() { if (! std::isfinite (s1[0]) || ! std::isfinite (s1[1]) || ! std::isfinite (s2[0]) || ! std::isfinite (s2[1])) reset(); }
            inline float process (float x, int ch, const Biquad& c) noexcept
            {
                const double y = c.b0 * x + s1[ch];
                s1[ch] = c.b1 * x - c.a1 * y + s2[ch];
                s2[ch] = c.b2 * x - c.a2 * y;
                return (float) y;
            }
        };

        /** Passa da a (w = 0) a b (w = 1); agli estremi restituisce il valore esatto. */
        inline float blend (float a, float b, float w) noexcept { return w >= 1.0f ? b : w <= 0.0f ? a : a + w * (b - a); }

        /** Coefficienti intermedi tra due filtri stabili (la regione stabile e' convessa: resta stabile). */
        inline Biquad mixBiquad (const Biquad& a, const Biquad& b, double m) noexcept
        {
            if (m <= 0.0) return a;
            if (m >= 1.0) return b;
            auto f = [m] (double u, double v) { return u + m * (v - u); };
            return { f (a.b0, b.b0), f (a.b1, b.b1), f (a.b2, b.b2), f (a.a1, b.a1), f (a.a2, b.a2) };
        }

        /** Comando levigato: due poli in serie (partenza e arrivo senza spigoli), frequenze in scala logaritmica.
            Da fermo v e' il valore esatto del parametro. */
        struct Slot
        {
            AudioParameterFloat* p = nullptr;   // nullptr = interruttore 0..1
            bool lg = false;
            int speed = 0;
            float raw = 0.0f, t = 0.0f, s1 = 0.0f, s2 = 0.0f, v = 0.0f, eps = 1.0e-4f;
            void set (float r) noexcept { raw = r; t = lg ? std::log (r) : r; }
            void jump() noexcept { s1 = s2 = t; v = raw; }
            bool step (float k) noexcept
            {
                if (s1 == t && s2 == t) { v = raw; return false; }
                s1 += (t - s1) * k; s2 += (s1 - s2) * k;
                if (std::abs (s1 - t) < eps && std::abs (s2 - t) < eps) { jump(); return false; }
                v = lg ? std::exp (s2) : s2;
                return true;
            }
        };

        /** Struttura di soli T che scivola in linea retta, campione per campione, verso i valori nuovi. */
        template <typename S, typename T>
        struct Glide
        {
            static constexpr int N = (int) (sizeof (S) / sizeof (T));
            static_assert (sizeof (S) % sizeof (T) == 0 && std::is_trivially_copyable_v<S>);
            S now {}, to {};
            T d[N] {};
            void start (int n) noexcept
            {
                const T* a = reinterpret_cast<const T*> (&now); const T* b = reinterpret_cast<const T*> (&to);
                for (int i = 0; i < N; ++i) d[i] = (b[i] - a[i]) / (T) n;
            }
            void tick() noexcept { T* a = reinterpret_cast<T*> (&now); for (int i = 0; i < N; ++i) a[i] += d[i]; }
            void end() noexcept { now = to; }
        };

        inline float softSat (float u) noexcept { return u / std::sqrt (1.0f + u * u); }

        /** Piega a triangolo: identita' in [-1, 1], poi riflessa (periodo 4). */
        inline float triFold (float u) noexcept
        {
            float m = std::fmod (u + 1.0f, 4.0f);
            if (m < 0.0f) m += 4.0f;
            return m < 2.0f ? m - 1.0f : 3.0f - m;
        }

        /** [A] Larghezza M/S misurata (In e Out identiche): w <= 1 -> M, S*w; w > 1 -> M*2^-(w-1), S*2^(w-1). */
        inline void applyWidth (float& l, float& r, float w) noexcept
        {
            if (std::abs (w - 1.0f) < 1.0e-4f) return;
            float m = 0.5f * (l + r), s = 0.5f * (l - r);
            if (w <= 1.0f) s *= w;
            else { const float e = std::exp2 (w - 1.0f); m /= e; s *= e; }
            l = m + s; r = m - s;
        }

        /** [A] Soft-clipper cubico sempre attivo (pendenza nell'origine +0,96 dB, tetto -0,1 dBFS, senza memoria,
            non sovracampionato come l'originale). */
        inline float clip (float v) noexcept
        {
            if (v > 1.3625f)  return 0.98855f;
            if (v < -1.3625f) return -0.98855f;
            return v * (1.117092f - 0.210911f * v * v);
        }

        //==========================================================================================================
        /** Motore della distorsione (9 tipi): pre-EQ -> guadagno -> waveshaper (+ bias da Overload) -> DC block
            -> post-EQ. Per ogni tipo: guadagno a piccolo segnale G0 (sinusoide 1 kHz a -40 dBFS) e livello di
            saturazione P (curva statica a 0 dBFS) misurati a quantita' 25/50/100 % [B]; y = P * (f(G x / P + b) - f(b)).
            Nessun sovracampionamento, come l'originale (stesso aliasing). */
        struct DistortCore
        {
            struct TypeDef { float g0[3]; float p[3]; float bias, ovBias; };
            static const TypeDef& typeDef (int t) noexcept
            {
                static const TypeDef d[9] = {
                    { { -0.6f,  2.4f,  6.9f }, { 1.0f,  0.33f,  0.04f  }, 0.25f, 0.50f },   // 0 coppia valvole: pari + dispari, potenza 0,75 oltre il ginocchio
                    { { -0.7f, -1.1f,  1.9f }, { 1.2f,  0.8f,   0.25f  }, 0.0f,  0.10f },   // 1 raddrizzatore: semionda negativa schiacciata (H2)
                    { { -0.2f,  1.6f, 13.2f }, { 0.97f, 0.51f,  0.22f  }, 0.0f,  0.05f },   // 2 crunch: clip duro simmetrico
                    { { -1.6f, -0.6f,  3.1f }, { 0.2f,  0.08f,  0.03f  }, 0.0f,  0.05f },   // 3 piega: wave-folder sinusoidale
                    { { -4.2f,  0.7f, 10.3f }, { 0.9f,  0.35f,  0.04f  }, 0.0f,  0.05f },   // 4 zap: lineare poi piega a triangolo (p = soglia d'ingresso)
                    { {  1.1f,  2.0f,  6.4f }, { 1.29f, 1.29f,  0.25f  }, 0.0f,  0.05f },   // 5 trasformatore morbido
                    { { -1.5f,  2.5f, 14.0f }, { 0.68f, 0.29f,  0.06f  }, 0.0f,  0.08f },   // 6 nastro (default)
                    { {  1.1f,  4.9f, 12.6f }, { 0.2f,  0.125f, 0.072f }, 0.15f, 0.20f },   // 7 quadra asimmetrica
                    { {  5.2f, 10.9f, 23.1f }, { 0.019f, 0.022f, 0.041f }, 0.05f, 0.20f } }; // 8 cassetta 4 piste
                return d[jlimit (0, 8, t)];
            }

            int type = 6;
            double sr = 48000.0;
            StereoBiquad pre[2], post[2], dc;
            int nPre = 0, nPost = 0;
            float gT = 1.0f, pT = 8.0f, bT = 0.0f;           // obiettivi del blocco
            float gNow = 1.0f, pNow = 8.0f, bNow = 0.0f;     // valori levigati
            float gEff = 1.0f, fb0 = 0.0f, sm = 0.01f;

            void prepare (double sampleRate)
            {
                sr = sampleRate;
                sm = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
                dc.c = Biquad::pass1 (sr, 10.0, true);
                setType (type, true);
                reset();
            }
            void reset()
            {
                for (auto& f : pre) f.reset();
                for (auto& f : post) f.reset();
                dc.reset();
                gNow = gT; pNow = pT; bNow = bT;
            }
            void setType (int t, bool force = false)
            {
                t = jlimit (0, 8, t);
                if (t == type && ! force) return;
                type = t;
                nPre = nPost = 0;
                auto lim = [this] (double f) { return jmin (f, 0.45 * sr); };
                switch (type)
                {
                    case 0:   // [B] passa-alto ripido ~45 Hz e passa-basso dolce ~6 kHz
                        pre[0].c = Biquad::pass2 (sr, 45.0, 0.7071, true); pre[1].c = pre[0].c; nPre = 2;
                        post[0].c = RetroDsp::lowPass1m (sr, lim (6000.0)); nPost = 1; break;
                    case 1:   // [B] +3,4 dB sotto ~200 Hz, passa-basso dolce ~12 kHz
                        post[0].c = Biquad::lowShelf1 (sr, 200.0, 3.4); post[1].c = RetroDsp::lowPass1m (sr, lim (12000.0)); nPost = 2; break;
                    case 2:
                        post[0].c = RetroDsp::lowPass1m (sr, lim (14000.0)); nPost = 1; break;
                    case 4:
                        post[0].c = RetroDsp::lowPass1m (sr, lim (9000.0)); nPost = 1; break;
                    case 5:   // [B] passa-alto ripido ~50 Hz ("trasformatore")
                        pre[0].c = Biquad::pass2 (sr, 57.0, 0.7071, true); pre[1].c = pre[0].c; nPre = 2; break;
                    case 6:   // [A] piccolo segnale (zona 25-40 Hz, misurato a 25 %): passa-alto risonante 24,4 Hz Q 1,28
                    {         // + mensola bassa 133 Hz Q 0,62 +3,49 dB (a 1 kHz lo stesso guadagno del filtro precedente)
                        const double al = std::sin (MathConstants<double>::twoPi * 133.0 / sr) / (2.0 * 0.62);
                        pre[0].c = Biquad::pass2 (sr, 24.4, 1.28, true); pre[1].c = Biquad::shelfAlpha (sr, 133.0, 3.49, al, true);
                        nPre = 2; break;
                    }
                    default: break;
                }
                for (auto& f : pre) f.reset();
                for (auto& f : post) f.reset();
            }
            /** amt 0..1 (0 = pulito), overload 0..1 (default 0,29: le tabelle sono misurate li'). */
            void setAmount (float amt, float overload)
            {
                const auto& d = typeDef (type);
                static const float xs[4] = { 0.0f, 0.25f, 0.5f, 1.0f };
                const float gs[4] = { 0.0f, d.g0[0], d.g0[1], d.g0[2] };
                const float ps[4] = { std::log (8.0f), std::log (d.p[0]), std::log (d.p[1]), std::log (d.p[2]) };
                const float ramp = jmin (1.0f, amt * 4.0f);   // sotto il 25 % l'Overload entra gradualmente
                // [B] Overload: circa +6 dB di drive per unita' e bias (asimmetria -> H2) prima del waveshaper
                const float gDb = table (xs, gs, amt) + 6.0f * (overload - 0.29f) * ramp;
                gT = std::pow (10.0f, gDb / 20.0f);
                float p = std::exp (table (xs, ps, amt));
                if (type == 4) p *= gT;   // zap: la tabella da' la soglia d'ingresso, l'uscita piega a soglia * guadagno
                pT = p;
                bT = (d.bias + d.ovBias * overload * overload) * ramp;
            }
            inline float shape (float u) const noexcept
            {
                switch (type)
                {
                    case 0:  return u / std::sqrt (std::sqrt (std::sqrt (1.0f + u * u)));   // u / (1+u^2)^(1/8): oltre il ginocchio cresce come u^0,75
                    case 1:  { if (u >= 0.0f) return softSat (u); return 0.12f * softSat (u * (1.0f / 0.12f)); }
                    case 2:
                    case 8:  return jlimit (-1.0f, 1.0f, u);
                    case 3:  return std::sin (u);
                    case 4:  return triFold (u);
                    case 7:  return jlimit (-1.06f, 1.0f, u);
                    default: return softSat (u);
                }
            }
            /** Una volta per campione, prima dei canali. fluxMul: modulazione casuale del drive (Flux). */
            inline void tick (float fluxMul) noexcept
            {
                gNow += (gT - gNow) * sm; pNow += (pT - pNow) * sm; bNow += (bT - bNow) * sm;
                gEff = gNow * fluxMul / jmax (1.0e-6f, pNow);
                fb0 = shape (bNow);
            }
            inline float process (float x, int ch) noexcept
            {
                for (int k = 0; k < nPre; ++k) x = pre[k].process (x, ch);
                float y = pNow * (shape (x * gEff + bNow) - fb0);
                y = dc.process (y, ch);
                for (int k = 0; k < nPost; ++k) y = post[k].process (y, ch);
                return y;
            }
        };
    }

    //==============================================================================================================
    class RetroColor : public EffectBase
    {
    public:
        static constexpr int kLatency = 64;   // [A] latenza dichiarata dall'originale (piu' il passa-tutto: picco a 66)

        explicit RetroColor (const Info& i) : EffectBase (i)
        {
            // --- le 8 manopole grandi (default: preset "Color Film")
            magnitude   = addFloat ("magnitude", juce::String (u8"Intensit\u00e0 globale"), 0.0f, 100.0f, 100.0f, "%", 0);
            noiseAmt    = addFloat ("noise", "Rumore", 0.0f, 100.0f, 12.38f, "%", 1);
            wobbleAmt   = addFloat ("wobble", "Oscillazione", 0.0f, 100.0f, 41.23f, "%", 1);
            distortAmt  = addFloat ("distort", "Distorsione", 0.0f, 100.0f, 25.0f, "%", 1);
            digitalAmt  = addFloat ("digital", "Digitale", 0.0f, 100.0f, 6.19f, "%", 1);
            spaceAmt    = addFloat ("space", "Spazio", 0.0f, 100.0f, 10.0f, "%", 1);
            lossAmt     = addFloat ("loss", "Perdita", 0.0f, 100.0f, 15.0f, "%", 1);
            echoAmt     = addFloat ("echo", "Eco", 0.0f, 100.0f, 15.0f, "%", 1);
            // --- distorsione
            distType    = addChoice ("distType", "Distorsione - Tipo", distTypeNames(), 6);
            distOverload = addFloat ("distOverload", "Distorsione - Sovraccarico", 0.0f, 100.0f, 29.02f, "%", 0);
            distMix     = addFloat ("distMix", "Distorsione - Mix", 0.0f, 100.0f, 100.0f, "%", 0);
            distFlux    = addFloat ("distFlux", "Distorsione - Flux", 0.0f, 100.0f, 7.41f, "%", 0);
            distLo      = addFloat ("distLo", "Distorsione - Filtro basso", 20.0f, 20000.0f, 20.0f, "Hz", 0, 632.0f);
            distHi      = addFloat ("distHi", "Distorsione - Filtro alto", 20.0f, 20000.0f, 20000.0f, "Hz", 0, 632.0f);
            distFilterMode = addChoice ("distFilterMode", "Distorsione - Modo filtro", { "Focus", "Taglio" }, 0);
            // --- rumore
            noiseTone   = addFloat ("noiseTone", "Rumore - Tono", -12.0f, 12.0f, 4.5f, "dB", 1);
            noisePrePost = addFloat ("noisePrePost", "Rumore - Pre/Post", 0.0f, 100.0f, 100.0f, "%", 0);
            noiseFollow = addFloat ("noiseFollow", "Rumore - Segue il segnale", 0.0f, 100.0f, 9.77f, "%", 0);
            noiseDuck   = addFloat ("noiseDuck", "Rumore - Duck", 0.0f, 100.0f, 0.0f, "%", 0);
            noiseFlux   = addFloat ("noiseFlux", "Rumore - Flux", 0.0f, 100.0f, 0.0f, "%", 0);
            noiseLo     = addFloat ("noiseLo", "Rumore - Taglio bassi", 20.0f, 20000.0f, 20.0f, "Hz", 0, 632.0f);
            noiseHi     = addFloat ("noiseHi", "Rumore - Taglio alti", 20.0f, 20000.0f, 20000.0f, "Hz", 0, 632.0f);
            // --- oscillazione (wow & flutter)
            wowFlutter  = addFloat ("wowFlutter", "Oscillazione - Wow/Flutter", 0.0f, 100.0f, 10.42f, "%", 0);
            wobbleRate  = addFloat ("wobbleRate", juce::String (u8"Oscillazione - Velocit\u00e0 wow"), 0.1f, 4.0f, 0.208f, "Hz", 2, 1.0f);
            flutterRate = addFloat ("flutterRate", juce::String (u8"Oscillazione - Velocit\u00e0 flutter"), 6.0f, 20.0f, 8.0f, "Hz", 1, 10.0f);
            wobbleStereo = addBool ("wobbleStereo", "Oscillazione - Stereo", false);
            wobbleShape = addFloat ("wobbleShape", "Oscillazione - Forma", -100.0f, 100.0f, 42.1f, "%", 0);
            wobbleWarp  = addFloat ("wobbleWarp", "Oscillazione - Deformazione", -100.0f, 100.0f, 36.84f, "%", 0);
            wobbleMix   = addFloat ("wobbleMix", "Oscillazione - Mix", 0.0f, 100.0f, 100.0f, "%", 0);
            wobbleFlux  = addFloat ("wobbleFlux", "Oscillazione - Flux", 0.0f, 100.0f, 44.1f, "%", 0);
            // --- digitale
            digitalRateBits = addFloat ("digitalRateBits", "Digitale - Frequenza/Bit", 0.0f, 100.0f, 14.91f, "%", 0);
            digitalSmooth   = addFloat ("digitalSmooth", "Digitale - Levigatura", 0.0f, 100.0f, 10.22f, "%", 0);
            digitalSputter  = addFloat ("digitalSputter", "Digitale - Batteria scarica", 0.0f, 100.0f, 30.28f, "%", 0);
            digitalDrive    = addFloat ("digitalDrive", "Digitale - Drive", 0.0f, 100.0f, 0.0f, "%", 0);
            digitalMix      = addFloat ("digitalMix", "Digitale - Mix", 0.0f, 100.0f, 100.0f, "%", 0);
            // --- spazio (riverbero a piastra) [C]
            spaceDecay    = addFloat ("spaceDecay", "Spazio - Durata", 0.2f, 10.0f, 1.6f, "s", 2, 1.5f);
            spacePreDelay = addFloat ("spacePreDelay", "Spazio - Predelay", 0.0f, 300.0f, 0.0f, "ms", 0, 50.0f);
            spaceWidth    = addFloat ("spaceWidth", "Spazio - Larghezza", -100.0f, 100.0f, 100.0f, "%", 0);
            spaceLo       = addFloat ("spaceLo", "Spazio - Taglio bassi", 20.0f, 20000.0f, 20.0f, "Hz", 0, 632.0f);
            spaceHi       = addFloat ("spaceHi", "Spazio - Taglio alti", 20.0f, 20000.0f, 20000.0f, "Hz", 0, 632.0f);
            spaceDuck     = addFloat ("spaceDuck", "Spazio - Duck", 0.0f, 100.0f, 0.0f, "%", 0);
            // --- perdita (nastro magnetico)
            lossWearFlutter = addFloat ("lossWearFlutter", "Perdita - Usura/Flutter", 0.0f, 100.0f, 28.12f, "%", 0);
            lossDropouts    = addFloat ("lossDropouts", "Perdita - Buchi", 0.0f, 100.0f, 0.0f, "%", 0);
            lossStereo      = addBool ("lossStereo", "Perdita - Usura stereo", true);
            lossFlutterRate = addFloat ("lossFlutterRate", juce::String (u8"Perdita - Velocit\u00e0 flutter"), 6.0f, 30.0f, 20.0f, "Hz", 1, 20.0f);
            lossFlux        = addFloat ("lossFlux", "Perdita - Flux", 0.0f, 100.0f, 10.0f, "%", 0);
            // --- eco
            echoTime     = addFloat ("echoTime", "Eco - Tempo", 2.0f, 8000.0f, 300.0f, "ms", 0, 300.0f);
            echoSync     = addChoice ("echoSync", "Eco - Sincro", echoSyncNames(), 6);
            echoFeedback = addFloat ("echoFeedback", "Eco - Ripetizioni", 0.0f, 120.0f, 20.36f, "%", 0);
            echoLo       = addFloat ("echoLo", "Eco - Taglio bassi", 20.0f, 20000.0f, 145.0f, "Hz", 0, 632.0f);
            echoHi       = addFloat ("echoHi", "Eco - Taglio alti", 20.0f, 20000.0f, 3504.0f, "Hz", 0, 632.0f);
            echoWidth    = addFloat ("echoWidth", "Eco - Larghezza", 0.0f, 200.0f, 150.0f, "%", 0);
            echoPingPong = addFloat ("echoPingPong", "Eco - Ping-pong", -100.0f, 100.0f, -38.14f, "%", 0);
            echoDuck     = addFloat ("echoDuck", "Eco - Duck", 0.0f, 100.0f, 41.52f, "%", 0);
            echoFlux     = addFloat ("echoFlux", "Eco - Flux", 0.0f, 100.0f, 10.42f, "%", 0);
            echoDistort  = addFloat ("echoDistort", "Eco - Distorsione nelle ripetizioni", 0.0f, 100.0f, 23.66f, "%", 0);
            // --- master
            inGain     = addFloat ("inGain", "Guadagno di ingresso", -18.0f, 18.0f, 0.0f, "dB", 1);
            outGain    = addFloat ("outGain", "Guadagno di uscita", -18.0f, 18.0f, 0.0f, "dB", 1);
            eqEnable   = addBool ("eqOn", "EQ master attivo", true);
            cutLo      = addFloat ("cutLo", "Taglio bassi", 20.0f, 20000.0f, 60.0f, "Hz", 0, 632.0f);
            cutLoMode  = addChoice ("cutLoMode", "Taglio bassi - Pendenza", { "Morbido", "Ripido" }, 0);
            cutHi      = addFloat ("cutHi", "Taglio alti", 20.0f, 20000.0f, 4994.0f, "Hz", 0, 632.0f);
            cutHiMode  = addChoice ("cutHiMode", "Taglio alti - Pendenza", { "Morbido", "Ripido" }, 0);
            tone       = addFloat ("tone", "Tono", -12.0f, 12.0f, -1.0f, "dB", 1);
            toneMode   = addChoice ("toneMode", "Tono - Modo", { "Tilt", "Medi" }, 1);
            compress   = addFloat ("compress", "Compressione", 0.0f, 100.0f, 39.87f, "%", 0);
            inWidth    = addFloat ("inWidth", "Larghezza in ingresso", 0.0f, 200.0f, 60.34f, "%", 0);
            outWidth   = addFloat ("width", "Larghezza", 0.0f, 200.0f, 100.0f, "%", 0);

            jassert (getParameters().size() <= (int) slots.size());
            for (auto* q : getParameters())
                if (auto* f = dynamic_cast<AudioParameterFloat*> (q))
                {
                    auto& s = slots[(size_t) f->getParameterIndex()];
                    s.p = f;
                    s.lg = f->range.start == 20.0f && f->range.end == 20000.0f;
                    s.eps = s.lg ? 7.0e-4f : 1.0e-4f * (f->range.end - f->range.start);
                }
            // questi spostano una linea di ritardo: piu' lenti, altrimenti si sente un guizzo d'intonazione
            for (auto* f : { wobbleShape, wobbleWarp, wowFlutter }) slots[(size_t) f->getParameterIndex()].speed = 1;
            for (auto* f : { echoWidth, echoFlux }) slots[(size_t) f->getParameterIndex()].speed = 2;
            sw[kWobStereo].speed = 1; sw[kHaas].speed = 2;
        }

        static StringArray distTypeNames()
        {
            return { "Coppia valvole", "Raddrizzatore", "Crunch", "Piega", "Zap", "Trasformatore morbido",
                     "Nastro", "Quadra asimmetrica", "Cassetta 4 piste" };
        }
        static StringArray echoSyncNames()
        {
            return { "Libero (ms)", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1/2D", "1/1" };
        }

        // ---------------------------------------------------------------------------------------------------
        // Valori per la grafica (solo lettura, aggiornati dal thread audio a ogni blocco)
        std::atomic<float> levelNoise { 0.0f }, levelWobble { 0.0f }, levelDistort { 0.0f }, levelDigital { 0.0f },
                           levelSpace { 0.0f }, levelLoss { 0.0f }, levelEcho { 0.0f };   // 0..1: quanto lavora ogni modulo
        std::atomic<float> wobblePhase { 0.0f }, flutterPhase { 0.0f };    // fase degli LFO (0..1)
        std::atomic<float> wobbleRateHz { 0.0f }, flutterRateHz { 0.0f };  // velocita' in uso
        std::atomic<float> wobbleDelayMs { 0.0f };   // ritardo attuale della testina (canale sinistro)
        std::atomic<float> wobbleCents { 0.0f };     // deviazione d'intonazione istantanea
        std::atomic<float> wobbleDepth { 0.0f };     // 0..1: profondita' attuale (picco-picco / 24 ms)
        std::atomic<float> compGainDb { 0.0f };      // guadagno del compressore (> 0 alza i passaggi piano, < 0 riduce)
        std::atomic<float> clipAmount { 0.0f };      // 0..1: quanto lavora il soft-clipper finale
        std::atomic<float> echoTimeMs { 0.0f };      // tempo dell'eco in uso (anche in sincro)

        float moduleLevel (int m) const
        {
            switch (m) { case 0: return levelNoise; case 1: return levelWobble; case 2: return levelDistort; case 3: return levelDigital;
                         case 4: return levelSpace; case 5: return levelLoss; case 6: return levelEcho; default: return 0.0f; }
        }

        /** Seme dei generatori casuali (applicato al prossimo prepareToPlay). */
        uint64 seed = 0x52433230ull;
        void setSeed (uint64 s) { seed = s; }

        double getTailLengthSeconds() const override { return 8.0; }

        // ---------------------------------------------------------------------------------------------------
        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            const double s = sr;
            for (int c = 0; c < 2; ++c)
            {
                wobRing[c].prepare ((int) (0.32 * s) + 16);   // ritardo massimo con Flux al 100%: circa 270 ms
                echoRing[c].prepare ((int) (8.1 * s) + 64);
                echoLoop[c].prepare ((int) (8.1 * s) + 64);
                echoSH[c].clear(); echoOH[c].clear();
                latRing[c].prepare (kLatency + 32);
            }
            haasRing.prepare ((int) (0.03 * s) + 16);
            preRing.prepare ((int) (0.31 * s) + 16);
            static const float fdnMs[8] = { 29.7f, 33.9f, 37.1f, 41.3f, 43.9f, 47.3f, 51.1f, 56.3f };
            for (int k = 0; k < 8; ++k)
            {
                fdnLen[k] = jmax (8, (int) std::round (fdnMs[k] * 0.001 * s));
                fdn[k].prepare (fdnLen[k] + 8);
                fdnDamp[k] = 0.0f;
            }
            static const float apMs[4] = { 4.77f, 3.59f, 12.73f, 9.31f };
            for (int k = 0; k < 4; ++k)
            {
                diff[k].len = jmax (4, (int) std::round (apMs[k] * 0.001 * s));
                diff[k].g = 0.65f;
                diff[k].r.prepare (diff[k].len + 8);
            }

            kG       = coefMs (10.0);
            kPar     = coefMs (30.0);
            kEchoT   = coefMs (100.0);
            kDrop    = coefMs (2.0);
            kFolA    = coefMs (25.0);  kFolR  = coefMs (47.0);    // [B] Follow: attacco ~25 ms, rilascio ~47 ms
            kDuckA   = coefMs (5.0);   kDuckR = coefMs (125.0);   // [B] Duck del rumore: attacco < 10 ms, rilascio ~125 ms
            kEchoR   = coefMs (250.0);                             // [C] Duck dell'eco: rilascio >= 250 ms
            kCompDet = coefMs (5.0);   kCompA = coefMs (8.0); kCompR = coefMs (60.0);   // [B] 7-10 ms / 55-65 ms
            dampK    = (float) (1.0 - std::exp (-MathConstants<double>::twoPi * 5000.0 / s));

            distCore.prepare (s);
            echoDist.type = 6;
            echoDist.prepare (s);
            echoDistZ.type = 6;
            echoDistZ.prepare (s);
            {
                // [A] kernel dell'eco misurati a 48 kHz: uscita (prese a T-1 .. T+11, errore -196 dB) e singolo passaggio
                // nel ricircolo (prese a T-1 .. T+10, errore -151 dB, quasi passa-tutto, guadagno in continua ~1)
                static const float ek[13] = { 0.0004f, 0.03277f, -0.34253f, 0.76298f, 0.38156f, 0.1216f, 0.03328f, 0.00843f,
                                              0.00204f, 0.00048f, 0.00011f, 0.00004f, 0.00001f };
                static const float lk[12] = { 0.00025f / 0.6f, 0.02102f / 0.6f, -0.22131f / 0.6f, 0.50462f / 0.6f, 0.20951f / 0.6f,
                                              0.06338f / 0.6f, 0.01692f / 0.6f, 0.00423f / 0.6f, 0.00101f / 0.6f, 0.00024f / 0.6f,
                                              0.00005f / 0.6f, 0.00001f / 0.6f };
                echoEKn = RetroDsp::resampleKernel (ek, s, echoEK, echoEKpre);
                echoLKn = RetroDsp::resampleKernel (lk, s, echoLK, echoLKpre);
            }
            for (auto* f : { &hissLp, &lowLp, &lowHp, &digHp1, &digHp2, &digShelf }) f->reset();
            for (auto* f : { &ntA, &ntB, &nLo, &nHi, &dLo, &dHi, &smOne, &smA, &smB, &sLo, &sHi, &eLo, &eHi, &eLoZ, &eHiZ,
                             &eqLo, &eqHi0, &eqHi1, &toneA, &toneB })
                f->reset();
            hissLp.c = RetroDsp::lowPass1m (s, jmin (12000.0, 0.45 * s));   // [B] fruscio: bianco con passa-basso dolce
            lowLp.c  = RetroDsp::lowPass1m (s, 300.0);                      // [B] componente grave del fruscio
            lowHp.c  = Biquad::pass1 (s, 25.0, true);
            digHp1.c = Biquad::pass1 (s, 20.0, true); digHp2.c = digHp1.c;   // [A] 2 poli bilineari a 20,0 Hz (verificati: -6,02 dB a 20 Hz)
            digShelf.c = RetroDsp::digitalShelf (s);                         // [A] mensola sugli acuti misurata (sostituisce l'anti-alias)
            // valori in cache: forzano il ricalcolo dei filtri al primo blocco
            cNoiseTone = cSmFc = cDecay = cEqT = 1.0e9f; cEqMode = cLoMode = cHiMode = -1.0f;
            cNoiseLo = cNoiseHi = cDistLo = cDistHi = cSpaceLo = cSpaceHi = cEchoLo = cEchoHi = cEqLo = cEqHi = -1.0f;

            // generatori casuali deterministici
            for (int c = 0; c < 2; ++c) noiseRng[c].seed (seed + 1 + (uint64) c);
            nfRng.seed (seed + 3); wobRng.seed (seed + 4); distRng.seed (seed + 5); lossRng.seed (seed + 6);
            dropRng.seed (seed + 7); echoRng.seed (seed + 8);
            nFluxRand.reset (nfRng); wobDrift.reset (wobRng); distRand.reset (distRng); echoRand.reset (echoRng);
            wearRand.reset (lossRng);
            for (int c = 0; c < 2; ++c) { wearRandC[c].reset (lossRng); wearFastC[c].reset (lossRng); }

            humPh = wowPh = flPh = lflPh = shPh = 0.0;
            envF = envD = envE = cEnv = 0.0f; cg = 0.0f;
            held[0] = held[1] = 0.0f;
            gDrop[0] = gDrop[1] = 1.0f; dropLeft[0] = dropLeft[1] = 0; dropNext[0] = dropNext[1] = 0; dropWasOn = false;
            prevWobD = 0.0f;
            lossFadeLen = jmax (1, (int) std::round (640.0 * s / 48000.0));   // [A] 640 campioni a 48 kHz
            lossFadeInv = 1.0f / (float) lossFadeLen; lossFadeN = 0;

            // scivolo dei comandi: ~10 ms (ritardi: 40 e 80 ms), un passo ogni kStep campioni
            static const double tau[3] = { 5.0, 20.0, 40.0 };
            for (int k = 0; k < 3; ++k) kSlot[k] = (float) (1.0 - std::exp (-(double) kStep / (tau[k] * 0.001 * s)));
            xfInc = (float) (1.0 / (0.015 * s));
            readParams();
            snap();
            fresh = true;
            setLatencySamples (kLatency);
            prepared = true;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0 || ! prepared) return;
            ScopedNoDenormals noDenormals;
            for (int c = 0; c < nc; ++c)   // un campione non valido in ingresso non deve bloccare inviluppi e riverbero
                for (auto* x = b.getWritePointer (c), *end = x + n; x != end; ++x)
                    if (! std::isfinite (*x)) *x = 0.0f;
            readParams();
            if (fresh) { fresh = false; if (moving) snap(); }   // primi valori dopo prepareToPlay: subito, senza scivolo

            static const float kAp[10] = { 0.0396f, -0.3821f, 0.8464f, 0.3518f, 0.1065f, 0.0284f, 0.0071f, 0.0017f, 0.0004f, 0.0001f };
            float* chL = b.getWritePointer (0);
            float* chR = nc > 1 ? b.getWritePointer (1) : nullptr;
            double eIn[7] {}, eDiff[7] {}, eNoise = 0.0, eOut = 0.0, eClip = 0.0;
            float minCg = 0.0f, maxCg = 0.0f;
            bool anyComp = false;
            const Vals& v = cv.now; const Coefs& f = cf.now;

            auto acc = [&eIn, &eDiff] (int m, const float (&a)[2], const float (&z)[2])
            {
                eIn[m] += (double) a[0] * a[0] + (double) a[1] * a[1];
                const double d0 = (double) z[0] - a[0], d1 = (double) z[1] - a[1];
                eDiff[m] += d0 * d0 + d1 * d1;
            };

            for (int i = 0; i < n; ++i)
            {
                float x[2] = { chL[i], chR != nullptr ? chR[i] : chL[i] };

                if (glideLeft == 0 && moving) controlTick();
                if (glideLeft > 0)
                {
                    cf.tick(); cv.tick();
                    if (--glideLeft == 0) { cf.end(); cv.end(); }
                    shapeNorm = v.shapeK > 0.01f ? 1.0f / std::tanh (v.shapeK) : 1.0f;
                }

                const float byp = v.sw[kBypass];
                if (byp >= 1.0f) { wobRing[0].push (x[0]); wobRing[1].push (x[1]); echoIdle (x); }   // le linee restano piene: riaccendendo niente salti
                else
                {
                    const float dry[2] = { x[0], x[1] };
                    // ---- ingresso
                    const float gi = inG.next (kG);
                    x[0] *= gi; x[1] *= gi;
                    RetroDsp::applyWidth (x[0], x[1], v.inW);

                    // inviluppi dell'ingresso (Follow/gate del rumore, duck di rumore, spazio ed eco)
                    const float pw = 0.5f * (x[0] * x[0] + x[1] * x[1]);
                    envF += (pw - envF) * (pw > envF ? kFolA : kFolR);
                    envD += (pw - envD) * (pw > envD ? kDuckA : kDuckR);
                    envE += (pw - envE) * (pw > envE ? kDuckA : kEchoR);

                    // ---- rumore (generato una volta, sommato prima e/o dopo secondo Pre/Post)
                    float nz[2] = { 0.0f, 0.0f };
                    const bool noiseOn = v.sw[kNoise] > 0.0f;
                    if (noiseOn)
                    {
                        makeNoise (nz);
                        if (v.sw[kNoise] < 1.0f) { nz[0] *= v.sw[kNoise]; nz[1] *= v.sw[kNoise]; }
                        eNoise += (double) nz[0] * nz[0] + (double) nz[1] * nz[1];
                        if (v.noisePre > 0.0f) { x[0] += v.noisePre * nz[0]; x[1] += v.noisePre * nz[1]; }
                    }

                    // ogni modulo entra ed esce in dissolvenza (sw: 0 = spento, 1 = acceso)
                    float a[2] = { x[0], x[1] };
                    auto stage = [&] (int m, auto&& fn)
                    {
                        const float w = v.sw[m];
                        a[0] = x[0]; a[1] = x[1];
                        fn();
                        if (w < 1.0f) for (int c = 0; c < 2; ++c) x[c] = RetroDsp::blend (a[c], x[c], w);
                        acc (m, a, x);
                    };
                    if (v.sw[kWobble] > 0.0f) stage (kWobble, [&] { doWobble (x); });
                    else { wobRing[0].push (x[0]); wobRing[1].push (x[1]); }
                    if (v.sw[kDist] > 0.0f)    stage (kDist, [&] { doDistort (x); });
                    if (v.sw[kDigital] > 0.0f) stage (kDigital, [&] { doDigital (x); });
                    if (v.sw[kSpace] > 0.0f)   stage (kSpace, [&] { doSpace (x); });
                    if (v.sw[kLoss] > 0.0f)    stage (kLoss, [&] { doLoss (x); });
                    if (v.sw[kEcho] > 0.0f)    stage (kEcho, [&] { doEcho (x); });
                    else echoIdle (x);

                    // ---- EQ master (il compressore ascolta il segnale prima dell'EQ, come nell'originale [A])
                    const float preP2 = 0.5f * (x[0] * x[0] + x[1] * x[1]);
                    for (int c = 0; c < 2; ++c)
                    {
                        float y = optional (eqLo, x[c], c, f.eqLo, v.sw[kEqLo]);
                        if (v.sw[kEqHi] > 0.0f)
                        {
                            float z = eqHi0.process (y, c, f.eqHi0);
                            if (v.sw[kHiHard] > 0.0f) z = eqHi1.process (z, c, f.eqHi1);
                            y = RetroDsp::blend (y, z, v.sw[kEqHi]);
                        }
                        if (v.sw[kTone] > 0.0f)
                            y = RetroDsp::blend (y, v.toneGain * toneB.process (toneA.process (y, c, f.toneA), c, f.toneB), v.sw[kTone]);
                        x[c] = y;
                    }

                    // ---- compressore "a perno" [A statica]: out_dB = P + (in_dB - P) / R, P = -10,8 dBFS di picco
                    if (v.compSlope > 0.0f || cg != 0.0f)   // spento: il guadagno torna a 0 dB coi suoi tempi, poi si ferma
                    {
                        // [B] il rilevatore dell'originale sente il taglio alti solo a meta': media in dB tra prima e dopo l'EQ
                        cEnv += ((float) std::sqrt ((double) preP2 * (0.5 * (x[0] * x[0] + x[1] * x[1]))) - cEnv) * kCompDet;
                        // [A] nessun tetto al guadagno: sotto circa -60 dBFS la curva si appiattisce dolcemente
                        // (livello equivalente con un fondo di -63,5 dBFS sommato in potenza)
                        const float L = (float) (10.0 * std::log10 (2.0 * (double) cEnv + 4.4668e-7));
                        const float tgt = (compP - L) * v.compSlope;
                        cg += (tgt - cg) * (tgt < cg ? kCompA : kCompR);
                        if (v.compSlope <= 0.0f && std::abs (cg) < 1.0e-3f) cg = 0.0f;
                        const float g = (float) fromDb (cg);
                        x[0] *= g; x[1] *= g;
                        minCg = anyComp ? jmin (minCg, cg) : cg; maxCg = anyComp ? jmax (maxCg, cg) : cg; anyComp = true;
                    }

                    // ---- rumore post (dopo EQ e compressore) [C posizione esatta]
                    if (noiseOn && v.noisePost > 0.0f) { x[0] += v.noisePost * nz[0]; x[1] += v.noisePost * nz[1]; }

                    // ---- soft-clipper sempre attivo, larghezza e guadagno d'uscita
                    for (int c = 0; c < 2; ++c)
                    {
                        const float u = x[c];
                        x[c] = RetroDsp::clip (u);
                        const double d = (double) x[c] - 1.117092 * u;
                        eClip += d * d; eOut += (double) u * u;
                    }
                    RetroDsp::applyWidth (x[0], x[1], v.outW);
                    const float go = outG.next (kG);
                    x[0] *= go; x[1] *= go;
                    if (byp > 0.0f) for (int c = 0; c < 2; ++c) x[c] = RetroDsp::blend (x[c], dry[c], byp);
                }

                // ---- latenza fissa + passa-tutto misurato [A]
                for (int c = 0; c < 2; ++c)
                {
                    latRing[c].push (x[c]);
                    float y = 0.0f;
                    for (int k = 0; k < 10; ++k) y += kAp[k] * latRing[c].at (kLatency + k);
                    x[c] = y;
                }
                chL[i] = x[0];
                if (chR != nullptr) chR[i] = x[1];
            }
            const bool noiseOn = v.sw[kNoise] > 0.0f, wobOn = v.sw[kWobble] > 0.0f, distOn = v.sw[kDist] > 0.0f, digOn = v.sw[kDigital] > 0.0f,
                       spaceOn = v.sw[kSpace] > 0.0f, lossOn = v.sw[kLoss] > 0.0f, echoOn = v.sw[kEcho] > 0.0f, bypassAll = v.sw[kBypass] >= 1.0f;

            // ---- valori per la grafica
            auto lv = [] (double d, double e) { return (float) jlimit (0.0, 1.0, std::sqrt (d / (e + 1.0e-9))); };
            {
                const double rmsN = std::sqrt (eNoise / (2.0 * n));
                levelNoise = noiseOn ? jlimit (0.0f, 1.0f, ((float) dB (rmsN) + 80.0f) / 60.0f) : 0.0f;
            }
            levelWobble  = wobOn ? lv (eDiff[1], eIn[1]) : 0.0f;
            levelDistort = distOn ? lv (eDiff[2], eIn[2]) : 0.0f;
            levelDigital = digOn ? lv (eDiff[3], eIn[3]) : 0.0f;
            levelSpace   = spaceOn ? lv (eDiff[4], eIn[4]) : 0.0f;
            levelLoss    = lossOn ? lv (eDiff[5], eIn[5]) : 0.0f;
            levelEcho    = echoOn ? lv (eDiff[6], eIn[6]) : 0.0f;
            clipAmount   = bypassAll ? 0.0f : lv (eClip, eOut);
            compGainDb   = anyComp ? (std::abs (minCg) > std::abs (maxCg) ? minCg : maxCg) : 0.0f;
            meterA = compGainDb.load();
            wobblePhase = (float) wowPh; flutterPhase = (float) flPh;
            wobbleRateHz = wowHz; flutterRateHz = flHz;
            wobbleDelayMs = wobOn ? prevWobD : 0.0f;
            wobbleCents = wobOn ? wobCents : 0.0f;
            wobbleDepth = wobOn ? jlimit (0.0f, 1.0f, (Dw + Df) / 24.0f) : 0.0f;
            echoTimeMs = (float) (echoDT * 1000.0 / sampleRate);
            sanitize();
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *magnitude, *noiseAmt, *wobbleAmt, *distortAmt, *digitalAmt, *spaceAmt, *lossAmt, *echoAmt;
        AudioParameterChoice *distType, *distFilterMode;
        AudioParameterFloat *distOverload, *distMix, *distFlux, *distLo, *distHi;
        AudioParameterFloat *noiseTone, *noisePrePost, *noiseFollow, *noiseDuck, *noiseFlux, *noiseLo, *noiseHi;
        AudioParameterFloat *wowFlutter, *wobbleRate, *flutterRate, *wobbleShape, *wobbleWarp, *wobbleMix, *wobbleFlux;
        AudioParameterBool  *wobbleStereo;
        AudioParameterFloat *digitalRateBits, *digitalSmooth, *digitalSputter, *digitalDrive, *digitalMix;
        AudioParameterFloat *spaceDecay, *spacePreDelay, *spaceWidth, *spaceLo, *spaceHi, *spaceDuck;
        AudioParameterFloat *lossWearFlutter, *lossDropouts, *lossFlutterRate, *lossFlux;
        AudioParameterBool  *lossStereo;
        AudioParameterFloat *echoTime, *echoFeedback, *echoLo, *echoHi, *echoWidth, *echoPingPong, *echoDuck, *echoFlux, *echoDistort;
        AudioParameterChoice *echoSync;
        AudioParameterFloat *inGain, *outGain, *cutLo, *cutHi, *tone, *compress, *inWidth, *outWidth;
        AudioParameterBool  *eqEnable;
        AudioParameterChoice *cutLoMode, *cutHiMode, *toneMode;

        /** [A] Profondita' (picco-picco del ritardo, ms) del wow in funzione della quantita'. */
        static float depthMs (float a)
        {
            static const float xs[11] = { 0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f };
            static const float ys[11] = { 0.0f, 0.645f, 1.404f, 2.310f, 3.410f, 4.774f, 6.511f, 8.795f, 11.937f, 16.529f, 23.875f };
            return RetroDsp::table (xs, ys, a);
        }

    private:
        using Ring = RetroDsp::Ring;
        double sampleRate = 48000.0;
        bool prepared = false;

        // ---- comandi: tutti passano da qui. A ogni blocco readParams legge gli obiettivi; finche' qualcosa si muove,
        // ogni kStep campioni controlTick fa avanzare gli Slot, ricalcola valori e filtri (compute) e li fa scivolare
        // campione per campione. Da fermo non costa nulla e i valori sono quelli esatti.
        static constexpr int kStep = 16;
        // interruttori in dissolvenza (i primi 7 = moduli, stesso ordine di moduleLevel)
        enum { kNoise, kWobble, kDist, kDigital, kSpace, kLoss, kEcho, kNLo, kNHi, kDLo, kDHi, kFocus, kRate, kSLo, kSHi, kLossStereo,
               kWobStereo, kELo, kEHi, kEDist, kCross, kHaas, kEqLo, kEqHi, kTone, kLoHard, kHiHard, kToneMid, kBypass, kSwitches };
        struct Coefs
        {
            Biquad ntA, ntB, nLo, nHi, dLo, dHi, smOne, smA, smB, sLo, sHi, eLo, eHi, eqLo, eqHi0, eqHi1, toneA, toneB;
            double warpM = 0.5;
        };
        struct Vals
        {
            float inW = 1.0f, outW = 1.0f, toneGain = 1.0f, compSlope = 0.0f;
            float noisePre = 0.0f, noisePost = 1.0f, folK = 36.0f, folMax = 0.0f, nDuckThr = 0.0f, nFlux = 0.0f;
            float shapeK = 0.0f, distFlux = 0.0f;
            float quant = 0.0f, sputT = 0.0f, driveG = 1.0f, smoothV = 0.0f;
            float spaceW = 1.0f, spaceDuck = 0.0f, fdnG[8] {};
            float wearD = 0.0f, flutD = 0.0f, flutM = 1.0f, lossFlux = 0.0f;
            float echoFb = 0.0f, echoCr = 1.0f, ppPos = 0.0f, ppNeg = 0.0f, haasD = 0.0f, echoMS = 1.0f, echoDuck = 0.0f, echoFlux = 0.0f;
            float sw[kSwitches] {};
        };
        RetroDsp::Glide<Coefs, double> cf;
        RetroDsp::Glide<Vals, float> cv;
        std::array<RetroDsp::Slot, 80> slots;   // per indice di parametro
        RetroDsp::Slot sw[kSwitches];
        float kSlot[3] { 0.05f, 0.05f, 0.05f }, xfInc = 0.001f;
        int glideLeft = 0;
        bool moving = false, fresh = false;
        float val (const AudioParameterFloat* p) const noexcept    { return slots[(size_t) p->getParameterIndex()].v; }     // levigato
        float target (const AudioParameterFloat* p) const noexcept { return slots[(size_t) p->getParameterIndex()].raw; }   // impostato
        using Filt = RetroDsp::FiltState;
        /** Filtro escludibile: w = 0 saltato, 1 inserito, in mezzo dissolvenza. */
        static inline float optional (Filt& f, float x, int c, const Biquad& q, float w) noexcept
        {
            return w <= 0.0f ? x : RetroDsp::blend (x, f.process (x, c, q), w);
        }

        float coefMs (double ms) const { return (float) (1.0 - std::exp (-1.0 / (ms * 0.001 * sampleRate))); }
        float kG = 0.002f, kPar = 0.001f, kEchoT = 0.0002f, kDrop = 0.01f, kFolA = 0.001f, kFolR = 0.001f, kDuckA = 0.004f,
              kDuckR = 0.0002f, kEchoR = 0.0001f, kCompDet = 0.004f, kCompA = 0.003f, kCompR = 0.0003f, dampK = 0.5f;

        // ---- master
        RetroDsp::Smooth inG, outG;
        Filt eqLo, eqHi0, eqHi1, toneA, toneB;
        float cEqLo = -1.0f, cEqHi = -1.0f, cEqT = 1.0e9f, cEqMode = -1.0f, cLoMode = -1.0f, cHiMode = -1.0f;
        float compP = -10.8f, cEnv = 0.0f, cg = 0.0f;
        Ring latRing[2];

        // ---- rumore
        RetroDsp::Smooth noiseLevel;
        RetroDsp::Rng noiseRng[2], nfRng;
        RetroDsp::SmoothRand nFluxRand;
        StereoBiquad hissLp, lowLp, lowHp;
        Filt ntA, ntB, nLo, nHi;
        bool ntOn = false, folOn = false, nDuckOn = false;
        float cNoiseTone = 1.0e9f, cNoiseLo = -1.0f, cNoiseHi = -1.0f;
        float hissSigma = 0.0f, lowSigma = 0.0f;
        double humPh = 0.0, humInc = 0.0;
        float envF = 0.0f, envD = 0.0f, envE = 0.0f;

        // ---- oscillazione
        Ring wobRing[2];
        RetroDsp::Rng wobRng; RetroDsp::SmoothRand wobDrift;
        RetroDsp::Smooth wobMix;
        double wowPh = 0.0, flPh = 0.0;
        float wowHz = 0.2f, flHz = 8.0f, DwT = 0.0f, DfT = 0.0f, dStdT = 0.0f, Dw = 0.0f, Df = 0.0f, dStd = 0.0f;
        float shapeNorm = 1.0f;
        float prevWobD = 0.0f, wobCents = 0.0f;

        // ---- distorsione
        RetroDsp::DistortCore distCore, distOld;   // distOld: tipo precedente, finche' dura la dissolvenza
        float typeXf = 0.0f, distA = 0.0f, distOv = 0.0f;
        RetroDsp::Smooth distMixS;
        RetroDsp::Rng distRng; RetroDsp::SmoothRand distRand;
        Filt dLo, dHi;
        float cDistLo = -1.0f, cDistHi = -1.0f;

        // ---- digitale
        bool qOn = false, driveOn = false;
        double shPh = 0.0, shInc = 1.0;
        float held[2] {}, cSmFc = 1.0e9f;
        StereoBiquad digHp1, digHp2, digShelf;
        Filt smOne, smA, smB;
        RetroDsp::Smooth digMixS, digGain, digXfS;   // digXfS: dissolvenza dry -> elaborato [A]

        // ---- spazio
        Ring preRing, fdn[8];
        RetroDsp::Allpass diff[4];
        int fdnLen[8] {}, preD = 0, preDOld = 0, preDT = 0;
        float preXf = 0.0f, fdnDamp[8] {}, cDecay = 1.0e9f, cSpaceLo = -1.0f, cSpaceHi = -1.0f;
        Filt sLo, sHi;
        RetroDsp::Smooth spaceDry, spaceWet;

        // ---- perdita
        RetroDsp::Rng lossRng, dropRng;
        RetroDsp::SmoothRand wearRand, wearRandC[2], wearFastC[2];
        float dropLambda = 0.0f;
        double lflPh = 0.0, lflInc = 0.0;
        float gDrop[2] { 1.0f, 1.0f }, dropDepth[2] { 1.0f, 1.0f };
        int dropLeft[2] {}, dropNext[2] {};
        bool dropWasOn = false;
        int lossFadeN = 0, lossFadeLen = 640; float lossFadeInv = 1.0f / 640.0f;   // dissolvenza d'avvio [A]

        // ---- eco
        Ring echoRing[2], echoLoop[2], haasRing;   // echoRing: ingresso (dopo il ping-pong); echoLoop: ricircolo gia' filtrato da LK
        RetroDsp::DistortCore echoDist, echoDistZ;   // primo passaggio / ricircolo
        RetroDsp::Rng echoRng; RetroDsp::SmoothRand echoRand;
        Filt eLo, eHi, eLoZ, eHiZ;                   // filtri Lo/Hi: primo passaggio / ricircolo (stessi coefficienti)
        RetroDsp::Smooth echoDry, echoWet;
        RetroDsp::FirHist echoSH[2], echoOH[2];      // storie per i kernel LK (ricircolo) ed EK (uscita)
        float echoEK[RetroDsp::FirHist::kMax] {}, echoLK[RetroDsp::FirHist::kMax] {};
        int echoEKn = 0, echoLKn = 0, echoEKpre = 0, echoLKpre = 0;
        double echoD = 0.0, echoDT = 0.0;
        float cEchoLo = -1.0f, cEchoHi = -1.0f;

        //==========================================================================================================
        // un filtro di taglio e' escluso agli estremi (20 Hz / 20 kHz)
        static bool cutsLow (float hz) noexcept  { return hz > 20.5f; }
        static bool cutsHigh (float hz) noexcept { return hz < 19900.0f; }

        void setCut (Biquad& c, float hz, bool high, double q, float& cache)
        {
            if (hz == cache) return;
            cache = hz;
            c = Biquad::pass2 (sampleRate, jmin ((double) hz, 0.45 * sampleRate), q, high);
        }

        /** [A] Filtro Lo/Hi dell'eco: due sezioni identiche di 1 ordine a fc (-6,02 dB a fc). */
        void setCutEcho (Biquad& c, float hz, bool high, float& cache)
        {
            if (hz == cache) return;
            cache = hz;
            c = RetroDsp::onePoleSquared (sampleRate, jmin ((double) hz, 0.45 * sampleRate), high);
        }

        /** [A] sotto rateA = 0,0985 il modulo Digitale e' lineare (nessuna riduzione di frequenza); oltre, Fs' misurata dalle
            immagini di alias di un tono a 1 kHz (Hz assoluti, interpolata in log). Algoritmo del sample&hold invariato [B]. */
        float digitalRate (float rateA) const
        {
            static const float fa[13] = { 0.0985f, 0.10f, 0.12f, 0.15f, 0.25f, 0.30f, 0.40f, 0.50f, 0.60f, 0.70f, 0.80f, 0.90f, 1.00f };
            static const float fv[13] = { 48000.0f, 47074.25f, 39194.13f, 31221.75f, 16272.67f, 12997.13f, 8881.38f, 6400.33f,
                                          4741.13f, 3553.5f, 2661.88f, 1967.25f, 1411.33f };
            float lfv[13];
            for (int k = 0; k < 13; ++k) lfv[k] = std::log (fv[k]);
            return jmin ((float) sampleRate, std::exp (RetroDsp::table (fa, lfv, rateA)));
        }

        // [A] frequenze dei tagli master con Magnitude (M = 0: 20 Hz e 20 kHz, cioe' esclusi)
        static float masterLo (float M, float hz) { return 20.0f * std::pow (1000.0f, M * (std::log (jmax (20.0f, hz) / 20.0f) / std::log (1000.0f))); }
        static float masterHi (float M, float hz) { return 20.0f * std::pow (1000.0f, 1.0f + M * (std::log (jmax (20.0f, hz) / 20.0f) / std::log (1000.0f) - 1.0f)); }

        /** Una volta per blocco: legge i parametri e decide cosa deve essere acceso (sui valori impostati, non su quelli
            levigati, cosi' un comando che passa da zero non spegne e riaccende niente). */
        void readParams()
        {
            const double sr = sampleRate;
            for (auto& s : slots)
                if (s.p != nullptr) { const float r = s.p->get(); if (r != s.raw) { s.set (r); moving = true; } }
            auto on = [this] (int i, bool b) { const float t = b ? 1.0f : 0.0f; if (t != sw[i].raw) { sw[i].set (t); moving = true; } };

            const float M = jlimit (0.0f, 1.0f, target (magnitude) * 0.01f);
            auto amt = [this, M] (const AudioParameterFloat* p) { return jlimit (0.0f, 1.0f, M * target (p) * 0.01f); };
            on (kBypass, M <= 0.0f);
            on (kNoise, amt (noiseAmt) > 0.0f);     on (kWobble, amt (wobbleAmt) > 0.0f);  on (kDist, amt (distortAmt) > 0.0f);
            on (kDigital, amt (digitalAmt) > 0.0f); on (kSpace, amt (spaceAmt) > 0.0f);    on (kLoss, amt (lossAmt) > 0.0f);
            on (kEcho, amt (echoAmt) > 0.0f);
            on (kNLo, cutsLow (target (noiseLo)));  on (kNHi, cutsHigh (target (noiseHi)));
            on (kDLo, cutsLow (target (distLo)));   on (kDHi, cutsHigh (target (distHi)));
            on (kSLo, cutsLow (target (spaceLo)));  on (kSHi, cutsHigh (target (spaceHi)));
            on (kELo, cutsLow (target (echoLo)));   on (kEHi, cutsHigh (target (echoHi)));
            on (kFocus, distFilterMode->getIndex() == 0);
            on (kWobStereo, wobbleStereo->get());   on (kLossStereo, lossStereo->get());
            {
                const float rateA = amt (digitalAmt) * jmin (1.0f, 2.0f * (1.0f - target (digitalRateBits) * 0.01f));
                on (kRate, rateA > 0.0985f && digitalRate (rateA) < (float) sr * 0.999f);
            }
            on (kEDist, target (echoDistort) > 0.0f);
            // [A] ricircolo completamente incrociato L <-> R per qualunque ping-pong diverso da 0 (verificato a +-10, -20, -38, +-100 %)
            on (kCross, std::abs (jlimit (-1.0f, 1.0f, target (echoPingPong) * 0.01f)) > 1.0e-6f);
            on (kHaas, haasSamples (target (echoWidth) * 0.01f) > 0.5f);
            const bool eq = eqEnable->get();
            on (kEqLo, eq && cutsLow (masterLo (M, target (cutLo))));
            on (kEqHi, eq && cutsHigh (masterHi (M, target (cutHi))));
            on (kTone, eq && std::abs (target (tone) * M * M) > 0.01f);
            on (kLoHard, cutLoMode->getIndex() != 0); on (kHiHard, cutHiMode->getIndex() == 1); on (kToneMid, toneMode->getIndex() != 0);

            // predelay e tempo dell'eco hanno gia' il loro passaggio (dissolvenza tra due letture, scivolo del nastro)
            preDT = jlimit (0, preRing.size() - 8, (int) std::round (target (spacePreDelay) * 0.001 * sr));
            {
                double ms = target (echoTime);
                const int sync = echoSync->getIndex();
                if (sync > 0)
                {
                    // [A] senza tempo dall'host vale 120 BPM (1/8 = 250 ms)
                    static const double beats[13] = { 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 3.0, 4.0 };
                    double bpm = 120.0;
                    if (auto* ph = getPlayHead())
                        if (auto pos = ph->getPosition())
                            if (auto bp = pos->getBpm())
                                if (*bp > 20.0 && *bp < 999.0) bpm = *bp;
                    ms = beats[jlimit (0, 12, sync - 1)] * 60000.0 / bpm;
                }
                echoDT = jlimit (1.0, (double) echoRing[0].size() - 16.0, ms * 0.001 * sr);
            }
            changeType();
        }

        // [A] larghezza dell'eco > 100 %: ritarda il canale SINISTRO del wet di (w - 1) * 20 ms
        float haasSamples (float w) const noexcept { return w > 1.0f ? (w - 1.0f) * 0.02f * (float) sampleRate : 0.0f; }

        /** Tipo di distorsione: il vecchio motore resta acceso e sfuma nel nuovo; un altro cambio aspetta la fine. */
        void changeType()
        {
            const int t = distType->getIndex();
            if (t == distCore.type || typeXf > 0.0f) return;
            if (cv.now.sw[kDist] > 0.0f) { distOld = distCore; typeXf = 1.0f; }
            distCore.setType (t);
            distCore.setAmount (distA, distOv);
            distCore.reset();
        }

        /** Tutto subito ai valori impostati (avvio). */
        void snap()
        {
            for (auto& s : slots) s.jump();
            for (auto& s : sw) s.jump();
            typeXf = preXf = 0.0f; preD = preDT;
            compute();
            cf.end(); cv.end();
            shapeNorm = cv.now.shapeK > 0.01f ? 1.0f / std::tanh (cv.now.shapeK) : 1.0f;
            glideLeft = 0; moving = false;
            for (auto* sm : { &inG, &outG, &noiseLevel, &wobMix, &distMixS, &digMixS, &digGain, &digXfS, &spaceDry, &spaceWet, &echoDry, &echoWet })
                sm->jump();
            Dw = DwT; Df = DfT; dStd = dStdT;
            echoD = echoDT;
            distCore.setType (distType->getIndex()); distCore.setAmount (distA, distOv);
            distCore.reset(); echoDist.reset(); echoDistZ.reset();
        }

        /** Un passo dei comandi (solo finche' qualcosa si muove). */
        void controlTick()
        {
            bool any = false;
            for (auto& s : slots) if (s.p != nullptr) any |= s.step (kSlot[s.speed]);
            for (auto& s : sw) any |= s.step (kSlot[s.speed]);
            moving = any;
            compute();
            for (int i = 0; i < kSwitches; ++i)
                if (cv.now.sw[i] <= 0.0f && cv.to.sw[i] > 0.0f) enter (i);
            if (cv.now.sw[kBypass] >= 1.0f && cv.to.sw[kBypass] < 1.0f) { inG.jump(); outG.jump(); cg = 0.0f; }
            cf.start (kStep); cv.start (kStep);
            glideLeft = kStep;
        }

        /** Qualcosa di spento si riaccende: riparte pulito (la dissolvenza copre l'avvio) invece che da resti vecchi. */
        void enter (int i)
        {
            switch (i)
            {
                case kNoise:   noiseLevel.jump(); for (auto* f : { &hissLp, &lowLp, &lowHp }) f->reset(); for (auto* f : { &ntA, &ntB, &nLo, &nHi }) f->reset(); break;
                case kWobble:  wobMix.jump(); Dw = Df = dStd = 0.0f; break;
                case kDist:    distMixS.jump(); typeXf = 0.0f; distCore.reset(); dLo.reset(); dHi.reset(); break;
                case kDigital: digMixS.jump(); digGain.jump(); digXfS.jump(); digHp1.reset(); digHp2.reset(); digShelf.reset(); [[fallthrough]];
                case kRate:    smOne.reset(); smA.reset(); smB.reset(); shPh = 1.0; break;
                case kSpace:   // la coda di quando era stato spento non deve tornare
                    spaceDry.jump(); spaceWet.jump(); sLo.reset(); sHi.reset(); preD = preDT; preXf = 0.0f;
                    preRing.clear(); for (auto& a : diff) a.r.clear(); for (auto& r : fdn) r.clear(); for (auto& d : fdnDamp) d = 0.0f; break;
                case kEcho:    echoDry.jump(); echoWet.jump(); echoD = echoDT; for (auto* f : { &eLo, &eHi, &eLoZ, &eHiZ }) f->reset(); [[fallthrough]];
                case kEDist:   echoDist.reset(); echoDistZ.reset(); break;
                case kNLo:     nLo.reset(); break;
                case kNHi:     nHi.reset(); break;
                case kDLo:     dLo.reset(); break;
                case kDHi:     dHi.reset(); break;
                case kSLo:     sLo.reset(); break;
                case kSHi:     sHi.reset(); break;
                case kELo:     eLo.reset(); eLoZ.reset(); break;
                case kEHi:     eHi.reset(); eHiZ.reset(); break;
                case kEqLo:    eqLo.reset(); break;
                case kEqHi:    eqHi0.reset(); eqHi1.reset(); break;
                case kHiHard:  eqHi1.reset(); break;
                case kTone:    toneA.reset(); toneB.reset(); break;
                default: break;
            }
        }

        /** Dai comandi levigati ai valori di lavoro (in cf.to e cv.to), con Magnitude; i filtri solo se cambiano. */
        void compute()
        {
            const double sr = sampleRate;
            Coefs& f = cf.to; Vals& o = cv.to;
            for (int i = 0; i < kSwitches; ++i) o.sw[i] = sw[i].v;
            // [A] Magnitude: ogni controllo interpolato nel dominio normalizzato dal valore neutro a quello impostato;
            // 0 = bypass totale (uscita = ingresso, a parte la latenza)
            const float M = jlimit (0.0f, 1.0f, val (magnitude) * 0.01f);
            auto amt = [this, M] (const AudioParameterFloat* p) { return jlimit (0.0f, 1.0f, M * val (p) * 0.01f); };
            const float aNoise = amt (noiseAmt), aWobble = amt (wobbleAmt), aDist = amt (distortAmt), aDig = amt (digitalAmt);
            const float aSpace = amt (spaceAmt), aLoss = amt (lossAmt), aEcho = amt (echoAmt);

            inG.target  = Decibels::decibelsToGain (M * val (inGain), -200.0f);
            outG.target = Decibels::decibelsToGain (M * val (outGain), -200.0f);
            o.inW  = 1.0f + M * (val (inWidth) * 0.01f - 1.0f);
            o.outW = 1.0f + M * (val (outWidth) * 0.01f - 1.0f);

            // ------------------------------------------------------------------ rumore
            // ------------------------------------------------------------------ rumore
            {
                // [A] livello rms del solo rumore (dBFS) per quantita' (Tone 0, Follow 0, Duck 0)
                static const float xs[5] = { 0.1238f, 0.25f, 0.5f, 0.75f, 1.0f };
                static const float ys[5] = { -63.2f, -46.9f, -31.3f, -23.8f, -19.4f };
                float L = -300.0f;
                if (aNoise > 0.0f) L = aNoise < xs[0] ? ys[0] + 42.0f * std::log10 (aNoise / xs[0]) : RetroDsp::table (xs, ys, aNoise);
                noiseLevel.target = aNoise > 0.0f ? Decibels::decibelsToGain (L + 19.4f, -300.0f) : 0.0f;   // componenti tarate per -19,4 dBFS
                const float pp = val (noisePrePost) * 0.01f;
                o.noisePre = jmin (1.0f, 2.0f * (1.0f - pp)); o.noisePost = jmin (1.0f, 2.0f * pp);
                // [B] Follow: gain_dB = min(Gmax, L_in + K), pendenza 1 dB/dB
                const float fol = val (noiseFollow) * 0.01f;
                folOn = fol > 0.001f;
                static const float fx[3] = { 0.0977f, 0.5f, 1.0f }, fk[3] = { 36.0f, 14.7f, 13.0f };
                o.folK = fol < 0.0977f ? 36.0f + 40.0f * (0.0977f - fol) / 0.0977f : RetroDsp::table (fx, fk, fol);
                o.folMax = 8.7f * jlimit (0.0f, 1.0f, (fol - 0.0977f) / 0.4023f);
                // [B] Duck: attenuazione 0,65 dB/dB sopra una soglia che scende con il Duck (1 -> -47,7 dBFS)
                const float dk = val (noiseDuck) * 0.01f;
                nDuckOn = dk > 0.0f; o.nDuckThr = 0.1f - 47.8f * dk;
                o.nFlux = val (noiseFlux) * 0.01f;
                // [A] Tone: tilt +-T (pivot ~800 Hz, transizione 125 Hz..4 kHz)
                const float T = val (noiseTone);
                if (T != cNoiseTone)
                {
                    cNoiseTone = T;
                    f.ntA = Biquad::lowShelf2 (sr, 400.0, -T); f.ntB = Biquad::highShelf2 (sr, jmin (1800.0, 0.4 * sr), T);
                }
                const bool nt = std::abs (T) > 0.01f || moving;   // in movimento resta inserito anche passando da 0 dB
                if (nt && ! ntOn) { ntA.reset(); ntB.reset(); }
                ntOn = nt;
                setCut (f.nLo, val (noiseLo), true, 0.5, cNoiseLo);
                setCut (f.nHi, val (noiseHi), false, 0.5, cNoiseHi);
                // [B] composizione a quantita' 100 %: ronzio 60 Hz (mono) -21,5 dBFS rms + fruscio decorrelato L/R
                const float srk = (float) std::sqrt (sr / 48000.0);   // densita' spettrale indipendente dalla frequenza di campionamento
                hissSigma = 0.0668f * srk; lowSigma = 0.1216f * srk;
                humInc = 60.0 / sr;
            }

            // ------------------------------------------------------------------ oscillazione
            {
                // [A] Wow<>Flutter moltiplica la quantita' prima della curva
                const float v = val (wowFlutter) * 0.01f;
                const float wa = aWobble * jmin (1.0f, 2.0f * (1.0f - v)), fa = aWobble * jmin (1.0f, 2.0f * v);
                wowHz = val (wobbleRate); flHz = val (flutterRate);
                DwT = depthMs (wa);
                DfT = depthMs (fa) * 0.193f * std::pow (8.0f / flHz, 0.45f);   // [A] flutter: x 0,193 a 8 Hz, dipende dalla velocita'
                const float fx = val (wobbleFlux) * 0.01f;
                dStdT = 6.6f * std::pow (fx, 1.4f) * (DwT + DfT) / 4.8f;   // [B] deriva casuale lenta (std in ms)
                wobMix.target = val (wobbleMix) * 0.01f;
                // [A/B] forma: tanh(k sin)/tanh(k), k dalla Forma; Deformazione = distorsione di fase dell'LFO
                static const float mx[5] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }, mk[5] = { 0.0f, 1.5f, 2.5f, 4.0f, 30.0f };
                o.shapeK = RetroDsp::table (mx, mk, 0.5f * (val (wobbleShape) * 0.01f + 1.0f));
                f.warpM = 0.5 + 0.45 * (double) jlimit (-1.0f, 1.0f, val (wobbleWarp) * 0.01f);
            }

            // ------------------------------------------------------------------ distorsione
            {
                distA = aDist; distOv = val (distOverload) * 0.01f;
                distCore.setAmount (distA, distOv);
                distMixS.target = std::pow (val (distMix) * 0.01f, 1.9f);   // [B] il Mix non e' lineare (~mix^1,9)
                o.distFlux = val (distFlux) * 0.01f;
                setCut (f.dLo, val (distLo), true, 0.5, cDistLo);
                setCut (f.dHi, val (distHi), false, 0.5, cDistHi);
            }

            // ------------------------------------------------------------------ digitale
            {
                const float v = val (digitalRateBits) * 0.01f;
                const float rateA = aDig * jmin (1.0f, 2.0f * (1.0f - v)), bitsA = aDig * jmin (1.0f, 2.0f * v);
                const float fsr = digitalRate (rateA);
                shInc = (double) fsr / sr;
                // [B] bit effettivi (quantizzatore senza livello zero), sotto il 30 % trascurabile
                static const float bx[8] = { 0.0f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.75f, 1.0f };
                static const float by[8] = { 16.0f, 12.0f, 7.7f, 5.9f, 4.6f, 3.6f, 2.8f, 1.0f };
                qOn = bitsA > 0.0f;
                o.quant = std::exp2 (1.0f - RetroDsp::table (bx, by, bitsA));
                // [B] Sputter: zona morta prima del quantizzatore, T ~ 0,5 * passo * sputter^1,4
                o.sputT = o.quant * 0.5f * std::pow (val (digitalSputter) * 0.01f, 1.4f);
                const float dr = val (digitalDrive) * 0.01f;
                driveOn = dr > 0.0f;
                o.driveG = Decibels::decibelsToGain (16.0f * dr);   // [B] 0..+16 dB con clip a +-1
                o.smoothV = val (digitalSmooth) * 0.01f;
                const float fc = (float) jmin (0.5 * fsr, 0.45 * sr);
                if (fc != cSmFc)
                {
                    cSmFc = fc;
                    f.smOne = RetroDsp::lowPass1m (sr, fc);
                    f.smA = Biquad::pass2 (sr, fc, 0.5412, false); f.smB = Biquad::pass2 (sr, fc, 1.3066, false);
                }
                // [A] guadagno G(a) misurato fino al 30 % (a = quantita' del modulo, indipendente dalla ripartizione Frequenza/Bit)
                static const float gx[5] = { 0.0f, 0.06f, 0.09f, 0.15f, 0.30f }, gy[5] = { 0.89125f, 0.87242f, 0.86252f, 0.84155f, 0.79636f };
                float G = RetroDsp::table (gx, gy, aDig);
                if (aDig > 0.30f)
                {
                    // [C] oltre il 30 % (non misurato): G(0,3) seguito dall'andamento relativo della vecchia legge in dB [B]
                    static const float rx[4] = { 0.0f, 0.02f, 0.5f, 1.0f }, ry[4] = { 0.0f, -0.4f, -2.3f, -5.7f };
                    static const float qx[5] = { 0.0f, 0.1f, 0.5f, 0.75f, 1.0f }, qy[5] = { 0.0f, -0.7f, -3.7f, -9.8f, -19.2f };
                    auto oldDb = [] (float ra, float ba) { return RetroDsp::table (rx, ry, ra) + RetroDsp::table (qx, qy, ba); };
                    const float rf = jmin (1.0f, 2.0f * (1.0f - v)), bf = jmin (1.0f, 2.0f * v);
                    G *= Decibels::decibelsToGain (oldDb (rateA, bitsA) - oldDb (0.30f * rf, 0.30f * bf));
                }
                digGain.target = G;
                // [A] dissolvenza dry -> elaborato alle quantita' basse: y = (1 - w) x + w G P(x), w = 1 - (1 - w_r)(1 - w_b),
                // w_r = 1 - exp(-rateA / 0,0019), w_b = (bitsA - 0,0058) / 0,0339 limitato a [0, 1]
                const float wr = 1.0f - std::exp (-rateA / 0.0019f), wb = jlimit (0.0f, 1.0f, (bitsA - 0.0058f) / 0.0339f);
                digXfS.target = 1.0f - (1.0f - wr) * (1.0f - wb);
                digMixS.target = val (digitalMix) * 0.01f;
            }

            // ------------------------------------------------------------------ spazio [C]
            {
                spaceDry.target = jmin (1.0f, 2.0f * (1.0f - aSpace));   // [A] legge del dry misurata
                spaceWet.target = jmin (1.0f, 2.0f * aSpace) * 0.35f;     // [C] livello del wet stimato
                const float T60 = val (spaceDecay);
                if (T60 != cDecay)
                {
                    cDecay = T60;
                    for (int k = 0; k < 8; ++k) o.fdnG[k] = std::pow (10.0f, -3.0f * (float) fdnLen[k] / (T60 * (float) sr));
                }
                o.spaceW = val (spaceWidth) * 0.01f;
                o.spaceDuck = val (spaceDuck) * 0.01f;
                setCut (f.sLo, val (spaceLo), true, 0.7071, cSpaceLo);
                setCut (f.sHi, val (spaceHi), false, 0.7071, cSpaceHi);
            }

            // ------------------------------------------------------------------ perdita
            {
                const float v = val (lossWearFlutter) * 0.01f;
                const float wa = aLoss * jmin (1.0f, 2.0f * (1.0f - v)), fa = aLoss * jmin (1.0f, 2.0f * v);
                // [A] usura lineare nel guadagno: g = 1 - 0,98 wa r(t), r in [0, 1] (stesso istante: -1,38 dB a 15 %, -5,84 a 50 %)
                o.wearD = 0.98f * wa;
                // [A] flutter: g = m + D cos(2 pi f t), D = 0,4899 fa + 0,1986 fa^2, m = 1 - 0,0857 fa - 0,1983 fa^2
                o.flutD = 0.4899f * fa + 0.1986f * fa * fa;
                o.flutM = 1.0f - 0.0857f * fa - 0.1983f * fa * fa;
                lflInc = val (lossFlutterRate) / sr;
                o.lossFlux = val (lossFlux) * 0.01f;
                dropLambda = 4.4f * aLoss * val (lossDropouts) * 0.01f;   // [B] eventi al secondo
            }

            // ------------------------------------------------------------------ eco
            {
                o.echoFb = val (echoFeedback) * 0.01f;   // [A] fb = 1,2 v: lineare fino al 120 % (eco 3 / eco 2 = fb)
                // [A] la seconda eco ha un guadagno in piu' (fb + c) / fb, senza dipendenza dalla frequenza: applicato al ricircolo
                static const float cfx[6] = { 0.0f, 0.06f, 0.12f, 0.204f, 0.36f, 1.2f }, cfy[6] = { 0.0f, 0.0103f, 0.035f, 0.0695f, 0.1189f, 0.1189f };
                o.echoCr = o.echoFb > 1.0e-6f ? 1.0f + RetroDsp::table (cfx, cfy, o.echoFb) / o.echoFb : 1.0f;
                // [A] ping-pong p = -1..1: ingresso L' = (1-p+) L + p- R, R' = (1-p-) R + p+ L
                const float p = jlimit (-1.0f, 1.0f, val (echoPingPong) * 0.01f);
                o.ppPos = jmax (0.0f, p); o.ppNeg = jmax (0.0f, -p);
                // [A] larghezza: < 100 % M/S con S * w; > 100 % ritarda il canale SINISTRO del wet di (w - 1) * 20 ms
                const float w = val (echoWidth) * 0.01f;
                o.haasD = haasSamples (w);
                o.echoMS = jmin (1.0f, w);
                o.echoDuck = val (echoDuck) * 0.01f;
                // [B] deriva casuale del tempo (Flux): deviazione standard ~2,1 % del tempo a Flux 10 % (260 campioni su
                // 250 ms, picchi circa +-600), lineare nel Flux; misurata solo a T = 250 ms
                o.echoFlux = 0.208f * val (echoFlux) * 0.01f;
                const float ed = val (echoDistort) * 0.01f;
                echoDist.setAmount (ed, 0.29f);
                echoDistZ.setAmount (ed, 0.29f);
                setCutEcho (f.eLo, val (echoLo), true, cEchoLo);
                setCutEcho (f.eHi, val (echoHi), false, cEchoHi);
                // [A] legge wet misurata (somme delle risposte all'impulso); il dry e' la stessa legge specchiata: D(a) = W(1 - a)
                static const float ex[15] = { 0.0f, 0.02f, 0.05f, 0.10f, 0.15f, 0.20f, 0.30f, 0.40f, 0.50f, 0.60f, 0.70f, 0.80f, 0.90f, 0.95f, 1.0f };
                static const float ew[15] = { 0.0f, 0.000457f, 0.010823f, 0.074989f, 0.173298f, 0.2766f, 0.458437f, 0.599452f,
                                              0.707906f, 0.792737f, 0.860493f, 0.915687f, 0.961408f, 0.9815f, 1.0f };
                echoDry.target = RetroDsp::table (ex, ew, 1.0f - aEcho);
                echoWet.target = RetroDsp::table (ex, ew, aEcho);
            }

            // ------------------------------------------------------------------ EQ master e compressore
            {
                const float fLo = masterLo (M, val (cutLo)), fHi = masterHi (M, val (cutHi));
                const float loHard = o.sw[kLoHard], hiHard = o.sw[kHiHard], mid = o.sw[kToneMid];   // 0..1 durante il cambio
                if (fLo != cEqLo || loHard != cLoMode)
                {
                    cEqLo = fLo; cLoMode = loHard;
                    const double fc = jmin ((double) fLo, 0.45 * sr);
                    // [A] Soft = passa-alto 1 ordine; Hard = 2 ordine risonante Q ~2,2
                    f.eqLo = RetroDsp::mixBiquad (Biquad::pass1 (sr, fc, true), Biquad::pass2 (sr, fc, 2.2, true), loHard);
                }
                if (fHi != cEqHi || hiHard != cHiMode)
                {
                    cEqHi = fHi; cHiMode = hiHard;
                    const double fc = jmin ((double) fHi, 0.45 * sr);
                    // [A] Soft = passa-basso 1 ordine; Hard = Linkwitz-Riley 4 ordine (-6 dB alla frequenza)
                    const Biquad half = Biquad::pass2 (sr, fc, 0.7071, false);
                    f.eqHi0 = RetroDsp::mixBiquad (RetroDsp::lowPass1m (sr, fc), half, hiHard);
                    f.eqHi1 = RetroDsp::mixBiquad (Biquad {}, half, hiHard);
                }
                // [A] Tone: mappatura quadratica => con Magnitude il valore in dB scala con M^2
                const float T = val (tone) * M * M;
                if (T != cEqT || mid != cEqMode)
                {
                    cEqT = T; cEqMode = mid;
                    // [B] Tilt (mid = 0): -T sotto, +T sopra, pivot ~770 Hz (piu' ripido di un tilt di 1 ordine)
                    // [B] Medi (mid = 1): campana larga centrata ~750 Hz di T dB, estremi a -T ("sorriso" se T < 0)
                    f.toneA = Biquad::lowShelf2 (sr, 400.0 - 200.0 * mid, -T * (1.0f + mid));
                    f.toneB = Biquad::highShelf2 (sr, jmin (1500.0 + 1700.0 * mid, 0.4 * sr), T * (1.0f - 3.0f * mid));
                    o.toneGain = Decibels::decibelsToGain (T * mid);
                }
                // [A] Compress: R = 1 + 2c + 0,95c^2 attorno al perno P = -10,8 dBFS di picco
                const float c = jlimit (0.0f, 1.0f, M * val (compress) * 0.01f);
                const float R = 1.0f + 2.0f * c + 0.95f * c * c;
                o.compSlope = 1.0f - 1.0f / R;
            }
        }

        //==========================================================================================================
        inline void makeNoise (float (&nz)[2]) noexcept
        {
            const Vals& o = cv.now; const Coefs& f = cf.now;
            // inviluppo dell'ingresso (dBFS di picco per una sinusoide)
            const float Lf = (float) dB (std::sqrt (2.0f * envF));
            float gdb = 0.0f;
            if (folOn) gdb = jmin (o.folMax, Lf + o.folK);
            if (nDuckOn) gdb -= jmax (0.0f, 0.65f * ((float) dB (std::sqrt (2.0f * envD)) - o.nDuckThr));
            if (o.nFlux > 0.0f) gdb += o.nFlux * 2.0f * nFluxRand.next (nfRng, 0.3 / sampleRate) * RetroDsp::SmoothRand::invStd;
            // [B] il rumore suona solo con segnale: muto sotto -100 dBFS, -15,6 dB a -80, pieno da -60 (rampa ~50 ms)
            float gate = jlimit (0.0f, 1.0f, (Lf + 100.0f) / 40.0f);
            gate = gate * gate * std::pow (jmax (gate, 1.0e-9f), 0.6f);
            const float g = noiseLevel.next (kG) * gate * (float) fromDb (gdb);

            // ronzio di rete 60 Hz con armoniche [A]: 120 -17 dB, 180 -27, 240 -29, 300 -34,5 (mono)
            humPh += humInc; if (humPh >= 1.0) humPh -= 1.0;
            const float th = (float) (humPh * MathConstants<double>::twoPi);
            const float s1 = std::sin (th), c2 = 2.0f * std::cos (th);
            const float s2 = c2 * s1, s3 = c2 * s2 - s1, s4 = c2 * s3 - s2, s5 = c2 * s4 - s3;
            const float hum = 0.1189f * s1 + 0.0168f * s2 + 0.00532f * s3 + 0.00423f * s4 + 0.00223f * s5;

            for (int c = 0; c < 2; ++c)
            {
                // fruscio decorrelato L/R: bianco con passa-basso ~12 kHz + componente grave (correlazione L/R totale ~0,6)
                const float w = hissLp.process (noiseRng[c].gauss() * hissSigma, c);
                const float lo = lowHp.process (lowLp.process (noiseRng[c].gauss() * lowSigma, c), c);
                float v = hum + w + lo;
                if (ntOn) v = ntB.process (ntA.process (v, c, f.ntA), c, f.ntB);
                v = optional (nLo, v, c, f.nLo, o.sw[kNLo]);
                v = optional (nHi, v, c, f.nHi, o.sw[kNHi]);
                nz[c] = v * g;
            }
        }

        inline float lfoShape (double ph) const noexcept
        {
            const double warpM = cf.now.warpM; const float shapeK = cv.now.shapeK;
            const double p = ph < warpM ? 0.5 * ph / warpM : 0.5 + 0.5 * (ph - warpM) / (1.0 - warpM);
            const float s = std::sin ((float) (p * MathConstants<double>::twoPi));
            return shapeK < 0.01f ? s : std::tanh (shapeK * s) * shapeNorm;
        }

        /** [A] Linea di ritardo modulata senza ritardo base fisso: il ritardo va da ~0 al picco-picco D. */
        inline void doWobble (float (&x)[2]) noexcept
        {
            Dw += (DwT - Dw) * kPar; Df += (DfT - Df) * kPar; dStd += (dStdT - dStd) * kPar;
            wowPh += (double) wowHz / sampleRate; if (wowPh >= 1.0) wowPh -= 1.0;
            flPh  += (double) flHz / sampleRate;  if (flPh >= 1.0) flPh -= 1.0;
            const float lw = lfoShape (wowPh), lf = lfoShape (flPh);
            // [A] modo Stereo: LFO del wow a destra sfasato di ~150 gradi, ampiezza 0,95 (il flutter resta mono)
            float lw2 = lw;
            const float ws = cv.now.sw[kWobStereo];
            if (ws > 0.0f) { double p2 = wowPh + 150.0 / 360.0; if (p2 >= 1.0) p2 -= 1.0; lw2 = RetroDsp::blend (lw, 0.95f * lfoShape (p2), ws); }
            float dr = 0.0f;
            if (dStd > 1.0e-4f) dr = jlimit (-3.0f, 3.0f, wobDrift.next (wobRng, 0.3 / sampleRate) * RetroDsp::SmoothRand::invStd);
            const float base = 0.5f * (Dw + Df) + 3.0f * dStd + 0.05f;
            const float msToS = (float) (0.001 * sampleRate);
            const float mix = wobMix.next (kG);
            for (int c = 0; c < 2; ++c)
            {
                const float dMs = base + 0.5f * Dw * (c == 0 ? lw : lw2) + 0.5f * Df * lf + dStd * dr;
                wobRing[c].push (x[c]);
                const float y = wobRing[c].read ((double) (dMs * msToS));
                x[c] += mix * (y - x[c]);
                if (c == 0)
                {
                    const float rate = 1.0f - (dMs - prevWobD) * msToS;
                    wobCents = 1200.0f * std::log2 (jmax (0.001f, rate));
                    prevWobD = dMs;
                }
            }
        }

        inline void doDistort (float (&x)[2]) noexcept
        {
            const Vals& o = cv.now; const Coefs& f = cf.now;
            float fm = 1.0f;
            if (o.distFlux > 0.0f)   // [C] Flux: modulazione casuale del drive, +-3 dB a 100 %
                fm = std::exp2 (o.distFlux * 0.5f * distRand.next (distRng, 1.5 / sampleRate) * RetroDsp::SmoothRand::invStd);
            distCore.tick (fm);
            const bool fading = typeXf > 0.0f;
            const float old = typeXf * typeXf * (3.0f - 2.0f * typeXf);
            if (fading) distOld.tick (fm);
            const float mx = distMixS.next (kG);
            for (int c = 0; c < 2; ++c)
            {
                const float in = x[c];
                float band = optional (dLo, in, c, f.dLo, o.sw[kDLo]);
                band = optional (dHi, band, c, f.dHi, o.sw[kDHi]);
                float y = distCore.process (band, c);
                if (fading) y += old * (distOld.process (band, c) - y);
                // [B] Focus: fuori banda passa pulito; Taglio: fuori banda eliminato
                if (o.sw[kFocus] > 0.0f) y += o.sw[kFocus] * (in - band);
                x[c] = in + mx * (y - in);
            }
            if (fading && (typeXf -= xfInc) <= 0.0f) { typeXf = 0.0f; changeType(); }   // intanto il tipo puo' essere cambiato ancora
        }

        /** [A/B] HP 20 Hz (2 poli) -> Drive -> sample&hold (accumulatore di fase, solo oltre rateA 0,0985) -> zona morta
            (Sputter) -> quantizzatore senza zero -> Smooth (passa-basso a Fs'/2) -> mensola acuti misurata -> guadagno G(a)
            -> dissolvenza dal dry (w) [A] -> Mix. */
        inline void doDigital (float (&x)[2]) noexcept
        {
            const Vals& o = cv.now; const Coefs& f = cf.now;
            const float rw = o.sw[kRate];   // riduzione di frequenza: 0 = esclusa, 1 = inserita
            bool take = true;
            if (rw > 0.0f) { shPh += shInc; take = shPh >= 1.0; if (take) shPh -= 1.0; }
            const float mx = digMixS.next (kG), gain = digGain.next (kG);
            const float wx = mx * digXfS.next (kG);   // [A] dissolvenza dry -> elaborato (per il Mix)
            auto quantize = [&] (float v)
            {
                if (! qOn) return v;
                const float av = std::abs (v);
                if (av < o.sputT) return 0.0f;
                return av > 0.0f ? std::copysign (o.quant * std::ceil (av / o.quant), v) : v;
            };
            for (int c = 0; c < 2; ++c)
            {
                float v = digHp2.process (digHp1.process (x[c], c), c);
                if (driveOn) v = jlimit (-1.0f, 1.0f, v * o.driveG);
                if (rw > 0.0f)
                {
                    if (take) held[c] = v;
                    const float h = quantize (held[c]);
                    const float one = smOne.process (h, c, f.smOne);
                    const float four = smB.process (smA.process (h, c, f.smA), c, f.smB);
                    const float r = one + o.smoothV * (four - one);
                    v = rw >= 1.0f ? r : RetroDsp::blend (quantize (v), r, rw);
                }
                else v = quantize (v);
                v = digShelf.process (v, c) * gain;
                x[c] += wx * (v - x[c]);
            }
        }

        /** [C] Piastra leggera: predelay -> 4 passa-tutto di diffusione -> FDN a 8 linee (Householder) con smorzamento. */
        inline void doSpace (float (&x)[2]) noexcept
        {
            static const float inSign[8] = { 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, -1.0f };
            static const float sL[8] = { 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, -1.0f, 1.0f, -1.0f };
            static const float sR[8] = { 1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, -1.0f, -1.0f };
            const Vals& p = cv.now; const Coefs& f = cf.now;
            const float in = 0.5f * (x[0] + x[1]);
            preRing.push (in);
            if (preXf <= 0.0f && preDT != preD) { preDOld = preD; preD = preDT; preXf = 1.0f; }
            float v = preRing.at (preD);
            if (preXf > 0.0f) { v += preXf * preXf * (3.0f - 2.0f * preXf) * (preRing.at (preDOld) - v); preXf -= xfInc; }
            for (auto& ap : diff) v = ap.process (v);
            float o[8], sum = 0.0f;
            for (int k = 0; k < 8; ++k) { o[k] = fdn[k].at (fdnLen[k] - 1); sum += o[k]; }
            const float h = -0.25f * sum;
            float wl = 0.0f, wr = 0.0f;
            for (int k = 0; k < 8; ++k)
            {
                fdnDamp[k] += (o[k] + h - fdnDamp[k]) * dampK;
                fdn[k].push (0.5f * v * inSign[k] + p.fdnG[k] * fdnDamp[k]);
                wl += o[k] * sL[k]; wr += o[k] * sR[k];
            }
            float w2[2] = { wl, wr };
            for (int c = 0; c < 2; ++c)
            {
                w2[c] = optional (sLo, w2[c], c, f.sLo, p.sw[kSLo]);
                w2[c] = optional (sHi, w2[c], c, f.sHi, p.sw[kSHi]);
            }
            const float m = 0.5f * (w2[0] + w2[1]), s = 0.5f * (w2[0] - w2[1]) * p.spaceW;
            float wet = spaceWet.next (kG);
            if (p.spaceDuck > 0.0f)
                wet *= (float) fromDb (-p.spaceDuck * 18.0f * jlimit (0.0f, 1.0f, ((float) dB (std::sqrt (2.0f * envE)) + 50.0f) / 40.0f));
            const float dry = spaceDry.next (kG);
            x[0] = x[0] * dry + wet * (m + s);
            x[1] = x[1] * dry + wet * (m - s);
        }

        int nextDropInterval() noexcept
        {
            const float u = jmax (1.0e-6f, dropRng.uni());
            return 1 + (int) jmin (1.0e9, -std::log ((double) u) / jmax (1.0e-3, (double) dropLambda) * sampleRate);
        }

        /** Perdita (modo magnetico): usura lenta casuale, flutter d'ampiezza, buchi casuali. */
        inline void doLoss (float (&x)[2]) noexcept
        {
            const Vals& o = cv.now;
            float gw[2] = { 1.0f, 1.0f };
            if (o.wearD > 0.0f)
            {
                const double inc = 0.5 / sampleRate;   // [B] spettro < 0,4 Hz (mediana 0,24 Hz)
                const float sh = wearRand.next (lossRng, inc);
                for (int c = 0; c < 2; ++c)
                {
                    // [B] correlazione L/R ~0,9 in modo Stereo; Flux rende l'usura piu' irregolare e meno correlata
                    float v = sh;
                    if (o.sw[kLossStereo] > 0.0f) v = RetroDsp::blend (sh, 0.9f * sh + 0.3f * wearRandC[c].next (lossRng, inc), o.sw[kLossStereo]);
                    if (o.lossFlux > 0.0f) v += o.lossFlux * 1.5f * wearFastC[c].next (lossRng, 1.2 / sampleRate);
                    const float u = jlimit (0.0f, 1.0f, 0.5f + 0.55f * v);
                    gw[c] = 1.0f - o.wearD * u * u * u;   // [A] lineare nel guadagno
                }
            }
            float fl = 1.0f;
            if (o.flutD > 0.0f)   // [A] fase 0 al primo campione dopo il reset, sempre mono
                fl = o.flutM + o.flutD * std::cos ((float) (lflPh * MathConstants<double>::twoPi));
            lflPh += lflInc; if (lflPh >= 1.0) lflPh -= 1.0;
            // [A] avvio: l'uscita del modulo sale linearmente da 0 a 1 in 640 campioni (a 48 kHz) dopo il reset
            if (lossFadeN < lossFadeLen) { fl *= jmin (1.0f, ((float) lossFadeN + 1.5f) * lossFadeInv); ++lossFadeN; }
            const bool dropOn = dropLambda > 0.0f;
            if (dropOn && ! dropWasOn) { dropNext[0] = nextDropInterval(); dropNext[1] = nextDropInterval(); dropLeft[0] = dropLeft[1] = 0; }
            dropWasOn = dropOn;
            for (int c = 0; c < 2; ++c)
            {
                float target = 1.0f;
                if (dropOn)
                {
                    if (dropLeft[c] > 0) { --dropLeft[c]; target = dropDepth[c]; }
                    else if (--dropNext[c] <= 0)
                    {
                        // [B] durata log-uniforme 12..250 ms (mediana ~55 ms), profondita' -20..-140 dB, L/R indipendenti
                        const float durMs = 12.0f * std::pow (250.0f / 12.0f, dropRng.uni());
                        dropLeft[c] = jmax (1, (int) (durMs * 0.001 * sampleRate));
                        dropDepth[c] = Decibels::decibelsToGain (-(20.0f + 120.0f * dropRng.uni()), -200.0f);
                        dropNext[c] = nextDropInterval();
                        target = dropDepth[c];
                    }
                }
                gDrop[c] += (target - gDrop[c]) * kDrop;
                x[c] *= gw[c] * fl * gDrop[c];
            }
        }

        /** [A a 48 kHz] Eco, come misurato: r1 = Filtri(in[n - T]) (primo passaggio); ricircolo z = Filtri(fb * LK * (r1 + z)
            ritardato), incrociato L/R se ping-pong diverso da 0; uscita = EK * (r1 + (1 + c/fb) z). Tutto e' calcolato con un
            campione di anticipo (letture a T-1 e T-2) cosi' le prese a T-1 dei kernel restano causali; a frequenze diverse da
            48 kHz i kernel ricampionati hanno un anticipo (echoEKpre / echoLKpre) tolto dalle letture.
            Poi larghezza (ritardo sul canale sinistro oltre il 100 %), duck [C] e legge wet/dry. */
        inline void doEcho (float (&x)[2]) noexcept
        {
            const Vals& e = cv.now; const Coefs& f = cf.now;
            echoD += (echoDT - echoD) * kEchoT;
            double d = echoD;
            if (e.echoFlux > 0.0f)
                d *= 1.0 + (double) (e.echoFlux * jlimit (-2.5f, 2.5f, echoRand.next (echoRng, 0.5 / sampleRate) * RetroDsp::SmoothRand::invStd));
            const float dw = e.sw[kEDist];
            if (dw > 0.0f) { echoDist.tick (1.0f); echoDistZ.tick (1.0f); }
            pushEcho (x);
            const double dIn = jmax (1.0, d - 1.0 - (double) echoEKpre);     // in[n - (T - 1)]
            const double dLoop = jmax (1.0, d - 2.0 - (double) echoLKpre);   // ricircolo: l'ultimo scritto e' del campione prima
            const float q[2] = { echoLoop[0].read (dLoop), echoLoop[1].read (dLoop) };
            float o[2];
            for (int c = 0; c < 2; ++c)
            {
                // primo passaggio
                float r1 = echoRing[c].read (dIn);
                if (dw > 0.0f) r1 = RetroDsp::blend (r1, echoDist.process (r1, c), dw);   // [C] distorsione nelle ripetizioni (non misurata)
                r1 = optional (eLo, r1, c, f.eLo, e.sw[kELo]);
                r1 = optional (eHi, r1, c, f.eHi, e.sw[kEHi]);
                // ricircolo [A]: completamente incrociato se ping-pong diverso da 0
                float z = RetroDsp::blend (q[c], q[1 - c], e.sw[kCross]);
                if (dw > 0.0f) z = RetroDsp::blend (z, echoDistZ.process (z, c), dw);
                z *= e.echoFb;
                z = optional (eLoZ, z, c, f.eLo, e.sw[kELo]);
                z = optional (eHiZ, z, c, f.eHi, e.sw[kEHi]);
                z = RetroDsp::loopLimit (z);   // [C] solo oltre 0 dBFS (auto-oscillazione sopra il 100 %)
                float u = r1 + z;
                if (e.sw[kEcho] < 1.0f) u *= e.sw[kEcho];   // accendendo/spegnendo: nessun gradino resta scritto nel ricircolo
                echoLoop[c].push (echoSH[c].process (u, echoLK, echoLKn));
                o[c] = echoOH[c].process (r1 + e.echoCr * z, echoEK, echoEKn);
            }
            float wl = o[0], wr = o[1];
            haasRing.push (wl);
            if (e.sw[kHaas] > 0.0f) wl = RetroDsp::blend (wl, haasRing.read ((double) e.haasD), e.sw[kHaas]);   // [A] oltre il 100 % ritardato il canale sinistro
            if (e.echoMS < 1.0f)
            {
                const float m = 0.5f * (wl + wr), s = 0.5f * (wl - wr) * e.echoMS;
                wl = m + s; wr = m - s;
            }
            float g = echoWet.next (kG);
            if (e.echoDuck > 0.0f)   // [C] duck dell'eco con il segnale d'ingresso (default 42 % -> circa -2 dB in coda)
                g *= (float) fromDb (-e.echoDuck * 10.0f * jlimit (0.0f, 1.0f, ((float) dB (std::sqrt (2.0f * envE)) + 50.0f) / 40.0f));
            const float dry = echoDry.next (kG);
            x[0] = x[0] * dry + g * wl;
            x[1] = x[1] * dry + g * wr;
        }

        /** [A] Ingresso dell'eco con il ping-pong (anche a eco spenta, cosi' accendendola non c'e' un gradino nella linea). */
        inline void pushEcho (const float (&x)[2]) noexcept
        {
            const float ppPos = cv.now.ppPos, ppNeg = cv.now.ppNeg;
            echoRing[0].push ((1.0f - ppPos) * x[0] + ppNeg * x[1]);
            echoRing[1].push ((1.0f - ppNeg) * x[1] + ppPos * x[0]);
        }

        /** Eco spenta: l'ingresso continua a riempire la linea (riaccendendo si sentono gli ultimi secondi), ricircolo vuoto. */
        inline void echoIdle (const float (&x)[2]) noexcept
        {
            pushEcho (x);
            for (int c = 0; c < 2; ++c)
            {
                echoLoop[c].push (0.0f);
                echoSH[c].push (0.0f); echoOH[c].push (0.0f);
            }
            haasRing.push (0.0f);
        }

        /** Protezione (una volta per blocco): stati non finiti azzerati. */
        void sanitize()
        {
            for (auto* f : { &hissLp, &lowLp, &lowHp, &digHp1, &digHp2, &digShelf }) f->sanitize();
            for (auto* f : { &ntA, &ntB, &nLo, &nHi, &dLo, &dHi, &smOne, &smA, &smB, &sLo, &sHi, &eLo, &eHi, &eLoZ, &eHiZ,
                             &eqLo, &eqHi0, &eqHi1, &toneA, &toneB })
                f->sanitize();
            for (auto& f : distCore.pre) f.sanitize();
            for (auto& f : distCore.post) f.sanitize();
            distCore.dc.sanitize();
            if (typeXf > 0.0f)
            {
                for (auto& f : distOld.pre) f.sanitize();
                for (auto& f : distOld.post) f.sanitize();
                distOld.dc.sanitize();
            }
            for (auto& f : echoDist.pre) f.sanitize();
            for (auto& f : echoDist.post) f.sanitize();
            echoDist.dc.sanitize();
            for (auto& f : echoDistZ.pre) f.sanitize();
            for (auto& f : echoDistZ.post) f.sanitize();
            echoDistZ.dc.sanitize();
            if (! std::isfinite (cg) || ! std::isfinite (cEnv)) { cg = 0.0f; cEnv = 0.0f; }
            bool bad = false;
            for (auto& v : fdnDamp) if (! std::isfinite (v)) bad = true;
            if (bad) { for (auto& v : fdnDamp) v = 0.0f; for (auto& r : fdn) r.clear(); }
            for (int c = 0; c < 2; ++c)
                if (! std::isfinite (echoRing[c].at (0)) || ! std::isfinite (echoLoop[c].at (0)) || ! echoSH[c].finite() || ! echoOH[c].finite())
                {
                    for (int k = 0; k < 2; ++k) { echoRing[k].clear(); echoLoop[k].clear(); echoSH[k].clear(); echoOH[k].clear(); }
                    break;
                }
            if (! std::isfinite (held[0]) || ! std::isfinite (held[1])) held[0] = held[1] = 0.0f;
            if (! std::isfinite (envF) || ! std::isfinite (envD) || ! std::isfinite (envE)) envF = envD = envE = 0.0f;
            for (auto& ap : diff) if (! std::isfinite (ap.r.at (0))) { for (auto& a2 : diff) a2.r.clear(); break; }
        }
    };
}
