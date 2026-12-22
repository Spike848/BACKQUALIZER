#pragma once
// Riduzione del rumore: reti neurali RNNoise (xiph, BSD) e DeepFilterNet (Rikorose, MIT/Apache), piu' un motore
// spettrale classico (MMSE-LSA, sempre incluso). I neurali lavorano a 48 kHz in blocchi da 480 campioni (10 ms), lo spettrale a passi da 240 (5 ms): qui si converte da/verso la frequenza
// della scheda audio e si riportano i blocchi della scheda (di qualsiasi lunghezza) a blocchi fissi.
// Incluso da AuditionEffects.h.

#if BQ_HAVE_RNNOISE
 extern "C" {
  #include "rnnoise.h"
 }
#endif
#if BQ_HAVE_DEEPFILTER
 #include "deep_filter.h"
#endif

namespace AuditionFx
{
    /** Un motore di riduzione del rumore: un canale, blocchi da 480 campioni a 48 kHz. */
    struct DenoiseEngine
    {
        virtual ~DenoiseEngine() = default;
        /** in e out: 480 campioni in scala -1..1. */
        virtual void process (const float* in, float* out) = 0;
        /** Attenuazione massima del rumore in dB (>= 100 = nessun limite). */
        virtual void setAttenuationLimit (float dB) = 0;
        /** Ritardo del motore in campioni a 48 kHz (oltre al blocco). */
        virtual int delay() const = 0;
        /** Post-filtro (solo DeepFilterNet): toglie ancora un po' di rumore residuo. */
        virtual void setPostFilter (bool) {}
        /** Svuota l'audio trattenuto dentro il motore (senza allocare). false = non possibile con questa libreria. */
        virtual bool reset() { return false; }
    };

   #if BQ_HAVE_RNNOISE
    struct RNNoiseEngine : DenoiseEngine
    {
        RNNoiseEngine() : st (rnnoise_create (nullptr)) { dry.assign (960, 0.0f); }
        ~RNNoiseEngine() override { if (st != nullptr) rnnoise_destroy (st); }
        bool ok() const { return st != nullptr; }

        void process (const float* in, float* out) override
        {
            // RNNoise lavora in scala 16 bit; il risultato e' in ritardo di 960 campioni (due blocchi)
            float tmp[480];
            for (int i = 0; i < 480; ++i) tmp[i] = in[i] * 32768.0f;
            rnnoise_process_frame (st, tmp, tmp);
            // limite di attenuazione: si rimescola un po' di segnale originale, ritardato allo stesso modo
            for (int i = 0; i < 480; ++i)
                out[i] = tmp[i] * (1.0f / 32768.0f) * (1.0f - mixDry) + dry[(size_t) i] * mixDry;
            dry.erase (dry.begin(), dry.begin() + 480);
            dry.insert (dry.end(), in, in + 480);
        }
        void setAttenuationLimit (float dB) override { mixDry = dB >= 99.0f ? 0.0f : std::pow (10.0f, -dB / 20.0f); }
        int delay() const override { return 960; }
        bool reset() override
        {
            // rnnoise_init azzera lo stato e ricollega il modello incluso: nessuna allocazione
            if (st == nullptr || rnnoise_init (st, nullptr) != 0) return false;
            std::fill (dry.begin(), dry.end(), 0.0f);
            return true;
        }

        DenoiseState* st = nullptr;
        std::vector<float> dry;
        float mixDry = 0.0f;
    };
   #endif

   #if BQ_HAVE_DEEPFILTER
    struct DeepFilterEngine : DenoiseEngine
    {
        DeepFilterEngine()
        {
            st = df_create (nullptr, 100.0f, nullptr);
            if (st != nullptr && (int) df_get_frame_length (st) != 480) { df_free (st); st = nullptr; }
        }
        ~DeepFilterEngine() override { if (st != nullptr) df_free (st); }
        bool ok() const { return st != nullptr; }

        void process (const float* in, float* out) override
        {
            float tmp[480];
            std::copy (in, in + 480, tmp);
            df_process_frame (st, tmp, out);
        }
        void setAttenuationLimit (float dB) override { if (st != nullptr) df_set_atten_lim (st, dB); }
        void setPostFilter (bool on) override { if (st != nullptr) df_set_post_filter_beta (st, on ? 0.02f : 0.0f); }
        int delay() const override { return BQ_DEEPFILTER_DELAY; }

        DFState* st = nullptr;
    };
   #endif


    /** Riduzione spettrale classica (MMSE-LSA, Ephraim-Malah) con stima automatica del rumore (statistiche minime).
        Non e' addestrata sul parlato: rispetta musica, canto e strumenti; ottima per fruscio, ventole, ronzii costanti.
        Finestra 960 campioni (20 ms) con sovrapposizione del 75%: 4 passi da 240 per ogni blocco da 480. */
    struct SpectralEngine : DenoiseEngine
    {
        static constexpr int frame = 960, hop = 240, fftOrder = 10, fftSize = 1 << fftOrder, bins = fftSize / 2 + 1;
        static constexpr int subLen = 40, numSub = 8;   // minimo su 8 x 40 passi da 5 ms = 1,6 s

        SpectralEngine() : fft (fftOrder)
        {
            win.resize (frame);
            for (int i = 0; i < frame; ++i) win[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * (i + 0.5) / frame));
            inBuf.assign (frame, 0.0f);
            ola.assign (frame, 0.0f);
            buf.assign ((size_t) fftSize * 2, 0.0f);
            for (auto* v : { &smooth, &noise, &prevGainPow, &gainPrev, &curMin, &raw, &pw, &scratch, &med })
                v->assign (bins, 0.0f);
            hist.assign ((size_t) (numSub * bins), 1.0e10f);
            std::fill (curMin.begin(), curMin.end(), 1.0e10f);
            std::fill (gainPrev.begin(), gainPrev.end(), 1.0f);
        }

        void process (const float* in, float* out) override
        {
            for (int part = 0; part < 480 / hop; ++part)
                step (in + part * hop, out + part * hop);
        }
        /** Un solo passo da 240 campioni: il canale lo chiama direttamente (attesa di 5 ms invece di 10). */
        void processHop (const float* in, float* out) { step (in, out); }
        void setAttenuationLimit (float dB) override { gMin = dB >= 99.0f ? 0.01f : std::pow (10.0f, -dB / 20.0f); }
        int delay() const override { return frame - hop; }
        bool reset() override
        {
            // via l'audio in memoria; la stima del rumore (solo statistiche) resta, cosi' non deve reimparare
            std::fill (inBuf.begin(), inBuf.end(), 0.0f);
            std::fill (ola.begin(), ola.end(), 0.0f);
            return true;
        }

    private:
        static float expint (float x)   // E1(x), approssimazione con errore < 1e-4 relativo
        {
            if (x < 1.0f)
                return -0.57721566f - std::log (jmax (1.0e-12f, x)) + x - x * x * 0.25f + x * x * x / 18.0f - x * x * x * x / 96.0f;
            return std::exp (-x) / x * (x * x + 2.334733f * x + 0.250621f) / (x * x + 3.330657f * x + 1.681534f);
        }

        void step (const float* in, float* out)
        {
            std::move (inBuf.begin() + hop, inBuf.end(), inBuf.begin());
            std::copy (in, in + hop, inBuf.end() - hop);
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < frame; ++i) buf[(size_t) i] = inBuf[(size_t) i] * win[(size_t) i];
            fft.performRealOnlyForwardTransform (buf.data(), true);

            ++frames;
            const bool warm = frames < 20;
            for (int k = 0; k < bins; ++k)
            {
                const float re = buf[(size_t) (2 * k)], im = buf[(size_t) (2 * k + 1)];
                const float p = re * re + im * im + 1.0e-20f;
                pw[(size_t) k] = p;
                // minimo della potenza smussata negli ultimi ~1,6 s
                smooth[(size_t) k] = warm ? p : 0.85f * smooth[(size_t) k] + 0.15f * p;
                curMin[(size_t) k] = jmin (curMin[(size_t) k], smooth[(size_t) k]);
                float m = curMin[(size_t) k];
                for (int s = 0; s < numSub; ++s) m = jmin (m, hist[(size_t) (s * bins + k)]);
                raw[(size_t) k] = warm ? smooth[(size_t) k] : m;
            }
            // protezione delle note: un suono tenuto e' "costante" come il rumore, ma stretto in frequenza.
            // Il rumore (fruscio, ventole) e' largo: si usa la mediana dei bin vicini (+-12, circa +-560 Hz),
            // cosi' i picchi delle note non entrano nella stima del rumore e non vengono abbassati.
            // mediana calcolata ogni 4 bin e interpolata in mezzo (varia lentamente: 4 volte meno calcoli)
            for (int k = 0; k < bins; k += 4)
            {
                const int a = jmax (0, k - 12), z = jmin (bins - 1, k + 12), cnt = z - a + 1;
                std::copy (raw.begin() + a, raw.begin() + z + 1, scratch.begin());
                std::nth_element (scratch.begin(), scratch.begin() + cnt / 2, scratch.begin() + cnt);
                med[(size_t) (k / 4)] = scratch[(size_t) (cnt / 2)];
            }
            for (int k = 0; k < bins; ++k)
            {
                const int j = k / 4, f = k % 4;
                const float m = f == 0 || j + 1 > (bins - 1) / 4 ? med[(size_t) j] : med[(size_t) j] + (med[(size_t) j + 1] - med[(size_t) j]) * (float) f * 0.25f;
                noise[(size_t) k] = (warm ? 1.0f : bias) * jmin (raw[(size_t) k], m);
            }
            for (int k = 0; k < bins; ++k)
            {
                const float p = pw[(size_t) k], nEst = noise[(size_t) k] + 1.0e-20f;
                // MMSE-LSA con SNR a priori "decision directed"
                const float gamma = jmin (1000.0f, p / nEst);
                const float xi = jmax (0.01f, 0.98f * prevGainPow[(size_t) k] / nEst + 0.02f * jmax (0.0f, gamma - 1.0f));
                const float v = xi * gamma / (1.0f + xi);
                const float gH1 = jmin (1.0f, xi / (1.0f + xi) * std::exp (0.5f * expint (jmax (1.0e-6f, v))));
                // OM-LSA (Cohen): dove non c'e' segnale utile il guadagno scende fino al limite scelto (Intensita'),
                // dove c'e' resta quello dell'LSA. p = probabilita' che nel bin ci sia segnale (assenza a priori 0,5)
                const float pres = 1.0f / (1.0f + (1.0f + xi) * std::exp (-jmin (v, 80.0f)));
                const float g = jlimit (gMin, 1.0f, std::pow (gH1, pres) * std::pow (gMin, 1.0f - pres));
                gainPrev[(size_t) k] = g;
                // la stima del passo dopo usa il guadagno sulla voce (gH1), non quello gia' abbassato dalla probabilita' di
                // assenza: con g le code e le alte della voce si spegnevano da sole
                prevGainPow[(size_t) k] = gH1 * gH1 * p;
            }
            if (frames % subLen == 0)
            {
                // nuova sottofinestra: si scarta la piu' vecchia
                std::copy (curMin.begin(), curMin.end(), hist.begin() + (ptrdiff_t) (subIndex * bins));
                subIndex = (subIndex + 1) % numSub;
                std::fill (curMin.begin(), curMin.end(), 1.0e10f);
            }
            // guadagno smussato in frequenza (meno "rumore musicale"), poi applicato
            for (int k = 0; k < bins; ++k)
            {
                const float g = k == 0 || k == bins - 1 ? gainPrev[(size_t) k]
                              : 0.25f * gainPrev[(size_t) k - 1] + 0.5f * gainPrev[(size_t) k] + 0.25f * gainPrev[(size_t) k + 1];
                buf[(size_t) (2 * k)] *= g;
                buf[(size_t) (2 * k + 1)] *= g;
            }
            fft.performRealOnlyInverseTransform (buf.data());
            // finestre radice di Hann in analisi e sintesi, sovrapposte al 75%: la somma vale 2
            for (int i = 0; i < frame; ++i) ola[(size_t) i] += buf[(size_t) i] * win[(size_t) i] * 0.5f;
            std::copy (ola.begin(), ola.begin() + hop, out);
            std::move (ola.begin() + hop, ola.end(), ola.begin());
            std::fill (ola.end() - hop, ola.end(), 0.0f);
        }

        juce::dsp::FFT fft;
        std::vector<float> win, inBuf, ola, buf, smooth, noise, prevGainPow, gainPrev, curMin, hist, raw, pw, scratch, med;
        float bias = 2.4f;   // il minimo sottostima la media del rumore: correzione (3 mangiava le alte della voce)
        int frames = 0, subIndex = 0;
        float gMin = 0.25f;
    };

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

    //==============================================================================
    /** Un canale: conversione di frequenza, passi fissi da 240 (i motori neurali raccolgono 2 passi = 480),
        ritorno alla frequenza della scheda. Lo spettrale lavora a passi da 240: 5 ms di attesa in meno. */
    struct DenoiseChannel
    {
        // 0 = DeepFilterNet, 1 = RNNoise, 2 = spettrale. Creati solo quando servono (thread dei messaggi);
        // il thread audio li legge dal puntatore atomico, pubblicato dopo la creazione.
        std::unique_ptr<DenoiseEngine> owned[3];
        std::atomic<DenoiseEngine*> engines[3] {};
        std::atomic<bool> failed[3] {};   // il modello non si e' caricato: non si riprova a ogni blocco

        /** Ritardo di ogni motore, noto anche prima di crearlo: la latenza non cambia quando un motore arriva. */
        static int delayOf (int e)
        {
            if (e == 0) return BQ_DEEPFILTER_DELAY;
            if (e == 1) return 960;
            return SpectralEngine::frame - SpectralEngine::hop;
        }
        /** Motore presente in questa versione (lo spettrale c'e' sempre). */
        static constexpr int G = 240;   // passo del canale a 48 kHz
        /** Attesa in piu' dei motori neurali (blocchi da 480 = 2 passi): fa parte del loro ritardo. */
        static int framingOf (int e) { return e == 2 ? 0 : G; }
        /** Ritardo totale di un percorso oltre al margine iniziale del canale. */
        static int pathDelayOf (int e) { return delayOf (e) + framingOf (e); }
        static bool canCreate (int e) { return e == 2 || (e == 0 && BQ_HAVE_DEEPFILTER != 0) || (e == 1 && BQ_HAVE_RNNOISE != 0); }
        // ritardo aggiunto al motore piu' veloce: cambiando motore la latenza (e l'allineamento con le altre tracce) non cambia
        std::vector<float> pad[3];
        // motori neurali: ingresso raccolto fino a 480 e uscita in coda, consumata a passi da 240
        std::vector<float> acc[3], outQ[3];
        int stagger = 0;   // 0 o 240: canali diversi calcolano il blocco neurale in passi diversi
        std::vector<float> hostIn, in48, out48, hostOut, tmp;
        SincResampler toModel, fromModel;
        /** Ritardo delle due conversioni, in campioni della scheda (0 a 48 kHz). */
        static double resampleDelay (double sr)
        {
            return std::abs (sr - 48000.0) < 0.5 ? 0.0 : SincResampler::halfFor (sr, 48000.0) + SincResampler::halfFor (48000.0, sr) * sr / 48000.0;
        }

        /** offset48: campioni (a 48 kHz) di sfasamento del blocco da 480. Canali e tracce diversi completano il
            loro blocco in momenti diversi, cosi' il calcolo pesante non cade tutto nello stesso blocco audio.
            Il ritardo totale non cambia: il margine iniziale si accorcia della stessa quantita'. */
        void prepare (double sr, int primeSamples, int offset48 = 0, int neuralStagger = 0)
        {
            stagger = neuralStagger;
            for (int e = 0; e < 3; ++e)
            {
                pad[e].reserve (1440 + 960 + 480);   // niente allocazioni nel thread audio (anche col ritardo di riserva)
                pad[e].clear();
                acc[e].reserve (960); outQ[e].reserve (1440);
                resetPath (e);
                if (auto* p = engines[e].load()) p->reset();   // thread dei messaggi, audio fermo: si riparte puliti
            }
            cur = oldIdx = -1;
            holdLeft = 0;
            for (auto* v : { &hostIn, &in48, &out48, &hostOut, &tmp }) { v->clear(); v->reserve (32768); }
            const int offsetHost = (int) std::lround (offset48 * sr / 48000.0);
            hostOut.assign ((size_t) juce::jmax (0, primeSamples - offsetHost), 0.0f);
            in48.assign ((size_t) offset48, 0.0f);
            if (std::abs (sr - 48000.0) >= 0.5) { toModel.prepare (sr, 48000.0); fromModel.prepare (48000.0, sr); }
            rate = sr;
        }

        static void take (std::vector<float>& v, int n) { v.erase (v.begin(), v.begin() + n); }

        /** Riparte dallo stesso punto del flusso di un altro canale (solo a 48 kHz: senza interpolatori).
            Serve quando L e R tornano diversi dopo essere stati elaborati una volta sola. Capacita' gia' riservate. */
        void copyStreamFrom (const DenoiseChannel& o)
        {
            hostIn.assign (o.hostIn.begin(), o.hostIn.end());
            in48.assign (o.in48.begin(), o.in48.end());
            out48.assign (o.out48.begin(), o.out48.end());
            hostOut.assign (o.hostOut.begin(), o.hostOut.end());
            for (int e = 0; e < 3; ++e)
            {
                pad[e].assign (o.pad[e].begin(), o.pad[e].end());
                acc[e].assign (o.acc[e].begin(), o.acc[e].end());
                outQ[e].assign (o.outQ[e].begin(), o.outQ[e].end());
            }
            stagger = o.stagger;
            cur = o.cur; oldIdx = o.oldIdx; holdLeft = o.holdLeft;
        }

        /** Percorso neurale vuoto: ritardo di raccolta sempre G (stagger in ingresso + coda in uscita). */
        void resetPath (int e)
        {
            acc[e].assign ((size_t) stagger, 0.0f);
            outQ[e].assign ((size_t) (G - stagger), 0.0f);
        }

        /** Un passo da 240 attraverso un motore, ritardato col suo "pad" fino al ritardo obiettivo. */
        void runPath (int e, DenoiseEngine* eng, const float* in, float* out)
        {
            if (e == 2)
            {
                if (eng != nullptr) static_cast<SpectralEngine*> (eng)->processHop (in, out);
                else std::copy (in, in + G, out);
            }
            else
            {
                auto& a = acc[e];
                auto& q = outQ[e];
                a.insert (a.end(), in, in + G);   // entro la capacita' riservata
                if (a.size() >= 480)
                {
                    float block[480];
                    if (eng != nullptr) eng->process (a.data(), block);
                    else std::copy (a.begin(), a.begin() + 480, block);
                    q.insert (q.end(), block, block + 480);
                    take (a, 480);
                }
                const int got = jmin (G, (int) q.size());
                std::copy (q.begin(), q.begin() + got, out);
                std::fill (out + got, out + G, 0.0f);   // non succede: la coda parte con il suo margine
                take (q, got);
            }
            auto& p = pad[e];
            if (p.empty()) return;
            p.insert (p.end(), out, out + G);   // entro la capacita' riservata
            std::copy (p.begin(), p.begin() + G, out);
            take (p, G);
        }

        void process (float* io, int n, int mode)
        {
            hostIn.insert (hostIn.end(), io, io + n);
            const bool same = std::abs (rate - 48000.0) < 0.5;
            if (same) { in48.insert (in48.end(), hostIn.begin(), hostIn.end()); hostIn.clear(); }
            else
            {
                const double ratio = rate / 48000.0;   // campioni della scheda per ogni campione a 48 kHz
                const int m = (int) std::floor ((double) ((int) hostIn.size() - 4) / ratio);
                if (m > 0)
                {
                    tmp.resize ((size_t) m);
                    const int used = toModel.process (ratio, hostIn.data(), tmp.data(), m);
                    in48.insert (in48.end(), tmp.begin(), tmp.end());
                    take (hostIn, jmin (used, (int) hostIn.size()));
                }
            }

            // stessa regola di updateLatency: la latenza dichiarata e' sempre quella vera
            const int target = canCreate (jlimit (0, 2, mode)) ? jlimit (0, 2, mode) : 2;
            int e = target;
            auto* eng = engines[e].load (std::memory_order_acquire);
            for (int tries = 0; tries < 2 && eng == nullptr; ++tries)   // motore non ancora pronto: un altro gia' creato
            {
                const int alt = (e + 1 + tries) % 3;
                if (auto* a = engines[alt].load (std::memory_order_acquire)) { eng = a; e = alt; }
            }
            // il motore di riserva e' piu' veloce: si ritarda della differenza, cosi' la latenza resta quella dichiarata
            const size_t want = (size_t) juce::jmax (0, pathDelayOf (target) - pathDelayOf (e));
            if (e != cur)
            {
                if (cur >= 0 && holdLeft > 0 && e == oldIdx) { holdLeft = 0; oldIdx = -1; }   // si torna al motore ancora in ascolto
                else if (cur >= 0)
                {
                    // motore cambiato: il nuovo riparte pulito (se la libreria lo permette) e senza ritardo vecchio;
                    // finche' non ha visto abbastanza audio nuovo si sente il vecchio, poi sfumatura di 10 ms
                    if (holdLeft <= 0) oldIdx = cur;   // durante un'attesa resta in ascolto il vecchio di prima
                    const bool clean = eng != nullptr && eng->reset();
                    pad[e].assign (want, 0.0f);   // entro la capacita' riservata
                    resetPath (e);
                    const int pathDelay = pathDelayOf (e) + (int) want;
                    holdLeft = (pathDelay + G - 1) / G + 2 + (clean ? 0 : 4);   // stato interno non azzerabile: un po' di rodaggio
                }
                cur = e;
            }
            {
                auto& p = pad[e];
                if (p.size() < want) p.insert (p.begin(), want - p.size(), 0.0f);          // entro la capacita' riservata
                else if (p.size() > want) p.erase (p.begin(), p.begin() + (long) (p.size() - want));
            }
            float frame[G], oldFrame[G];
            while (in48.size() >= (size_t) G)
            {
                runPath (e, eng, in48.data(), frame);
                if (holdLeft > 0)
                {
                    // il vecchio motore continua col suo ritardo; il nuovo entra solo quando la sua uscita e' tutta audio nuovo
                    runPath (oldIdx, engines[oldIdx].load (std::memory_order_acquire), in48.data(), oldFrame);
                    // ultimi 2 passi: sfumatura di 10 ms dal vecchio al nuovo
                    --holdLeft;
                    if (holdLeft >= 2) std::copy (oldFrame, oldFrame + G, frame);
                    else
                    {
                        const int base = (1 - holdLeft) * G;   // 0 nel primo passo, G nel secondo
                        for (int i = 0; i < G; ++i)
                            frame[i] = oldFrame[i] + (frame[i] - oldFrame[i]) * ((float) (base + i) + 0.5f) * (1.0f / (2.0f * G));
                        if (holdLeft == 0) oldIdx = -1;
                    }
                }
                out48.insert (out48.end(), frame, frame + G);
                take (in48, G);
            }

            if (same) { hostOut.insert (hostOut.end(), out48.begin(), out48.end()); out48.clear(); }
            else
            {
                const double ratio = 48000.0 / rate;
                const int m = (int) std::floor ((double) ((int) out48.size() - 4) / ratio);
                if (m > 0)
                {
                    tmp.resize ((size_t) m);
                    const int used = fromModel.process (ratio, out48.data(), tmp.data(), m);
                    hostOut.insert (hostOut.end(), tmp.begin(), tmp.end());
                    take (out48, jmin (used, (int) out48.size()));
                }
            }

            const int avail = jmin (n, (int) hostOut.size());
            std::copy (hostOut.begin(), hostOut.begin() + avail, io);
            std::fill (io + avail, io + n, 0.0f);   // non dovrebbe mai servire: c'e' il margine iniziale
            take (hostOut, avail);
        }

        double rate = 48000.0;
        // cambio di motore: cur = motore usato finora, oldIdx = quello che si sente ancora per holdLeft passi da 240
        int cur = -1, oldIdx = -1, holdLeft = 0;
    };

    //==============================================================================
    // Riduzione rumore (DeepFilterNet / RNNoise / spettrale)
    //==============================================================================
    class NoiseReduction : public EffectBase, private AsyncUpdater
    {
    public:
        explicit NoiseReduction (const Info& i) : EffectBase (i)
        {
            mode      = addChoice ("engine", "Motore", { juce::String (u8"DeepFilterNet (voce, qualit\u00e0 migliore)"), "RNNoise (voce, leggero)",
                                                       "Spettrale (musica, canto, fruscio costante)" }, 0);
            postFilter = addBool ("postFilter", "Pulizia extra (DeepFilterNet)", false);
            gate      = addFloat ("gate", "Silenzio tra le parole", 0.0f, 100.0f, 0.0f, "%", 0);
            intensity = addChoice ("intensity", juce::String (u8"Intensit\u00e0"), { "Leggera (fino a -6 dB)", "Media (fino a -12 dB)", "Forte (fino a -18 dB)",
                                                                "Molto forte (fino a -30 dB)", "Massima" }, 1);
            channels  = addChoice ("channels", "Canali", { "Stereo", juce::String (u8"Mono (met\u00e0 CPU, per un microfono)") }, 0);
            outGain   = addFloat ("gain", "Guadagno di output", -12.0f, 12.0f, 0.0f, "dB", 1);
        }

        static float limitFor (int index)
        {
            const float lim[] = { 6.0f, 12.0f, 18.0f, 30.0f, 100.0f };
            return lim[jlimit (0, 4, index)];
        }

        static bool hasDeepFilter() { return BQ_HAVE_DEEPFILTER != 0; }
        static bool hasRNNoise()    { return BQ_HAVE_RNNOISE != 0; }

        bool isAvailable() const { return true; }   // il motore spettrale c'e' sempre (resta solo per DspSelfTest)

        String statusText() const
        {
            String s;
            const int m = mode->getIndex();
            if (m == 0 && ! hasDeepFilter()) s << "DeepFilterNet non disponibile: uso un altro motore. ";
            if (m == 1 && ! hasRNNoise())    s << "RNNoise non disponibile: uso un altro motore. ";
            if (m == 2) s << "Il rumore viene misurato da solo nelle pause (servono 1-2 secondi). ";
            if (autoLinked.load()) s << juce::String (u8"L e R identici: elaborati una volta sola (met\u00e0 CPU). ");
            s << "Latenza " << String (getLatencySamples() * 1000.0 / jmax (1.0, uiSampleRate.load()), 1) << " ms. "
              << "Funziona a 48 kHz: a frequenze diverse l'audio viene convertito.";
            return s;
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            uiSampleRate = sr;
            quietSamples = 0;
            frozen = false;
            gateEnv = 0.0f; gateDb = 0.0f; gateGain = 1.0f; floorDb = -90.0f; subMinDb = 200.0f; floorCount = floorIndex = 0;
            std::fill (std::begin (floorHist), std::end (floorHist), -90.0f);
            lastPost = ! postFilter->get();   // riapplica al primo blocco
            // si crea solo il motore scelto, e il secondo canale solo in stereo (thread dei messaggi, mai nel thread audio):
            // ogni modello DeepFilterNet costa circa 200 ms e 10 MB
            wantStereo = channels->getIndex() == 0;
            createNeededEngines();
            // ogni motore con il suo ritardo (niente allineamento al piu' lento): RNNoise 30 ms, spettrale 20 ms, DeepFilterNet 40 ms
            // margine: un passo da 240 a 48 kHz (piu' i campioni dell'interpolazione) nella frequenza della scheda
            // con conversione: anche i campioni trattenuti dagli interpolatori (4 in ingresso, 4 a 48 kHz in uscita)
            const int prime = (int) std::ceil ((double) DenoiseChannel::G * sr / 48000.0)
                            + (std::abs (sr - 48000.0) < 0.5 ? 0 : 4 + (int) std::ceil (4.0 * sr / 48000.0) + 2);
            // sfasamenti 0 / 160 campioni a 48 kHz (interi anche a 44,1, 88,2 e 96 kHz: L e R restano allineati
            // al campione); a frequenze dove non sono interi non si sfasa
            const bool exact = std::abs (160.0 * sr / 48000.0 - std::round (160.0 * sr / 48000.0)) < 1.0e-9;
            static std::atomic<int> instanceCounter { 0 };
            const int base = instanceCounter++;
            for (int c = 0; c < 2; ++c)
            {
                const int phase = (base * 2 + c) % 4;   // passo sfasato (0/160) e blocco neurale sfasato (0/240)
                ch[c].prepare (sr, prime, exact ? (phase % 2) * 160 : 0, (phase / 2) * DenoiseChannel::G);
            }
            primeSamples = prime;
            linked = false; fadeLeft = fadeTotal = 0; monoRun = 0;
            updateLatency();
            lastLimit = -1.0f;
            gainNow = -1.0f;
            reduction = 0.0f;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0) return;
            // NaN/Inf in ingresso (plugin o driver difettosi) rovinerebbero per sempre lo stato dei motori: a zero
            for (int c = 0; c < nc; ++c)
                for (auto* x = b.getWritePointer (c), *end = x + n; x != end; ++x)
                    if (! std::isfinite (*x)) *x = 0.0f;
            const float lim = limitFor (intensity->getIndex());
            if (lim != lastLimit)
            {
                lastLimit = lim;
                for (auto& c : ch) for (auto& e : c.engines) if (auto* p = e.load()) p->setAttenuationLimit (lim);
            }
            const int m = mode->getIndex();
            const bool mono = channels->getIndex() == 1 || nc < 2;
            // stereo con L e R identici (microfono duplicato): dopo 1 s si elabora una volta sola (vedi wantLinked)
            if (! mono && nc == 2)
            {
                const bool same = std::memcmp (b.getReadPointer (0), b.getReadPointer (1), sizeof (float) * (size_t) n) == 0;
                monoRun = same ? jmin (monoRun + n, 1 << 30) : 0;
            }
            else monoRun = 0;
            // motore cambiato (o passaggio a stereo) e non ancora creato: lo crea il thread dei messaggi
            wantStereo = ! mono;   // la stessa decisione usata qui sotto per elaborare L e R separati
            if (needsEngine (m, ! mono) || m != latencyMode.load()) triggerAsyncUpdate();
            // il ritardo audio segue la latenza pubblicata (latencyMode): cambia motore solo quando updateLatency
            // ha dichiarato la nuova latenza, cosi' ritardo reale e dichiarato non si separano mai
            const int lm = latencyMode.load();
            const int pm = lm >= 0 ? lm : m;
            if (postFilter->get() != lastPost)
            {
                lastPost = postFilter->get();
                for (auto& c : ch) for (auto& e : c.engines) if (auto* p = e.load()) p->setPostFilter (lastPost);
            }

            // silenzio in ingresso (sotto -120 dBFS) da piu' della latenza: tutto cio' che e' in coda e' gia' silenzio,
            // quindi si "congela" il motore e si esce silenzio senza calcolare nulla. Al ritorno del segnale si
            // riparte dallo stesso stato: ritardo e allineamento restano identici.
            float peak = 0.0f;
            for (int c = 0; c < nc; ++c) peak = jmax (peak, b.getMagnitude (c, 0, n));
            quietSamples = peak < 1.0e-6f ? jmin (quietSamples + n, 1 << 30) : 0;   // -120 dBFS
            if (freezeWhenSilent && quietSamples > declaredLatency.load() + (int) (0.1 * sampleRate))
            {
                b.clear();
                frozen = true;
                meterA = reduction;
                return;
            }
            frozen = false;

            double inE = 0.0, outE = 0.0;
            for (int c = 0; c < nc; ++c) for (int i = 0; i < n; ++i) inE += (double) b.getSample (c, i) * b.getSample (c, i);

            // L e R "legati": una sola elaborazione (Canali = Mono, oppure in automatico quando L e R sono identici da 1 s).
            // I passaggi sono sfumati sul lato destro, cosi' non si sente nessun salto.
            const bool at48 = std::abs (sampleRate - 48000.0) < 0.5;
            const bool wantLinked = nc < 2 || mono || (autoMono && monoRun >= (int) sampleRate);
            if (nc == 2 && wantLinked != linked)
            {
                const float wNow = currentWeight();
                const bool rightStale = linked && fadeLeft <= 0;                          // il destro non veniva elaborato
                const bool inHold = fadeLeft > 0 && fadeTotal - fadeLeft < fadeHold;    // il destro e' ancora "vecchio"
                if (! wantLinked)
                {
                    if (rightStale)
                    {
                        // il canale destro riparte dal punto del sinistro (stesso flusso fino a qui); il suo motore ha uno
                        // stato vecchio: per latenza + 50 ms a destra si tiene il sinistro, poi si sfuma in 50 ms
                        if (at48) ch[1].copyStreamFrom (ch[0]);
                        startFade (1.0f, 0.0f, declaredLatency.load() + (int) (0.05 * sampleRate), (int) (0.05 * sampleRate));
                    }
                    else startFade (wNow, 0.0f, 0, (int) (0.05 * sampleRate));   // il destro e' aggiornato: si sfuma da dove si e'
                }
                else if (inHold) fadeLeft = 0;                                    // il destro non e' affidabile: subito il sinistro
                else startFade (wNow, 1.0f, 0, (int) (0.02 * sampleRate));
                linked = wantLinked;
            }
            autoLinked = linked && ! mono && nc == 2;

            if (nc < 2)
                ch[0].process (b.getWritePointer (0), n, pm);
            else
            {
                auto* l = b.getWritePointer (0);
                auto* r = b.getWritePointer (1);
                if (linked) for (int i = 0; i < n; ++i) l[i] = 0.5f * (l[i] + r[i]);   // con L = R resta identico
                if (linked && fadeLeft <= 0)   // tutto il sinistro: niente calcolo a destra
                {
                    ch[0].process (l, n, pm);
                    std::copy (l, l + n, r);
                }
                else
                {
                    ch[0].process (l, n, pm);
                    ch[1].process (r, n, pm);
                    if (fadeLeft > 0)
                    {
                        for (int i = 0; i < n; ++i)
                        {
                            const float w = weightAt (fadeTotal - fadeLeft + i);   // peso del sinistro sul lato destro
                            r[i] = w * l[i] + (1.0f - w) * r[i];
                        }
                        fadeLeft = jmax (0, fadeLeft - n);
                    }
                }
            }

            applyGate (b, nc, n);
            // guadagno sfumato (~10 ms): niente scalini mentre si muove la manopola
            const float gT = (float) fromDb (outGain->get());
            if (gainNow < 0.0f) gainNow = gT;
            if (gainNow == gT) b.applyGain (gT);
            else
            {
                const float kg = (float) coef (10.0, sampleRate);
                for (int i = 0; i < n; ++i)
                {
                    gainNow = gT + kg * (gainNow - gT);
                    for (int c = 0; c < nc; ++c) b.setSample (c, i, b.getSample (c, i) * gainNow);
                }
                if (std::abs (gainNow - gT) < 1.0e-5f) gainNow = gT;
            }
            for (int c = 0; c < nc; ++c) for (int i = 0; i < n; ++i) outE += (double) b.getSample (c, i) * b.getSample (c, i);
            if (inE > 1.0e-7)
            {
                const float r = (float) jlimit (-60.0, 0.0, 10.0 * std::log10 ((outE + 1.0e-12) / inE));
                reduction = 0.8f * reduction + 0.2f * r;
            }
            meterA = reduction;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterChoice *mode, *intensity, *channels;
        AudioParameterFloat *outGain, *gate;
        AudioParameterBool* postFilter;
        bool freezeWhenSilent = true;   // solo per i test
        bool autoMono = true;           // L = R: una sola elaborazione (spento solo nei test di confronto)
        bool isAutoLinked() const { return autoLinked.load(); }
        void flushPendingForTest() { handleUpdateNowIfNeeded(); }
        ~NoiseReduction() override { cancelPendingUpdate(); }

        static bool canCreate (int e) { return DenoiseChannel::canCreate (e); }

        /** Quanti motori esistono (per i test). */
        int numEnginesCreated() const
        {
            int n = 0;
            for (auto& c : ch) for (auto& e : c.engines) n += e.load() != nullptr ? 1 : 0;
            return n;
        }
        bool isFrozen() const { return frozen; }

    private:
        bool needsEngine (int m, bool stereo) const
        {
            const int e = jlimit (0, 2, m);
            if (! canCreate (e)) return false;
            auto missing = [e] (const DenoiseChannel& c) { return c.engines[e].load() == nullptr && ! c.failed[e].load(); };
            return missing (ch[0]) || (stereo && missing (ch[1]));
        }

        void createEngine (DenoiseChannel& c, int e)
        {
            if (c.engines[e].load() != nullptr || c.failed[e].load() || ! canCreate (e)) return;
            std::unique_ptr<DenoiseEngine> p;
           #if BQ_HAVE_DEEPFILTER
            if (e == 0) { auto x = std::make_unique<DeepFilterEngine>(); if (x->ok()) p = std::move (x); }
           #endif
           #if BQ_HAVE_RNNOISE
            if (e == 1) { auto x = std::make_unique<RNNoiseEngine>(); if (x->ok()) p = std::move (x); }
           #endif
            if (e == 2) p = std::make_unique<SpectralEngine>();
            if (p == nullptr) { c.failed[e] = true; return; }
            p->setAttenuationLimit (limitFor (intensity->getIndex()));
            p->setPostFilter (postFilter->get());
            c.owned[e] = std::move (p);
            c.engines[e].store (c.owned[e].get(), std::memory_order_release);
        }

        void createNeededEngines()
        {
            // lo spettrale (leggerissimo) c'e' sempre su entrambi i canali: e' la riserva mentre il motore scelto
            // si crea (ritardato della differenza, cosi' la latenza resta quella dichiarata)
            createEngine (ch[0], 2);
            createEngine (ch[1], 2);
            const int e = jlimit (0, 2, mode->getIndex());
            createEngine (ch[0], e);
            if (wantStereo.load()) createEngine (ch[1], e);
        }

        void handleAsyncUpdate() override { createNeededEngines(); updateLatency(); }

        /** Latenza del motore scelto (thread dei messaggi). */
        void updateLatency()
        {
            const int m = jlimit (0, 2, mode->getIndex());
            const int e = canCreate (m) ? m : 2;
            latencyMode = m;
            declaredLatency = primeSamples + (int) std::round (DenoiseChannel::pathDelayOf (e) * sampleRate / 48000.0 + DenoiseChannel::resampleDelay (sampleRate));
            setLatencySamples (declaredLatency.load());
        }
        int primeSamples = 0;
        std::atomic<int> latencyMode { -1 };
        std::atomic<int> declaredLatency { 0 };   // copia per il thread audio (setLatencySamples la scrive il thread dei messaggi)
        bool linked = false;
        int fadeLeft = 0, fadeTotal = 0, fadeHold = 0, fadeLen = 1;
        float fadeW0 = 0.0f, fadeW1 = 0.0f;

        /** Peso del sinistro sul lato destro durante una sfumatura: fermo a w0 per "hold" campioni, poi verso w1. */
        float weightAt (int pos) const
        {
            if (pos < fadeHold) return fadeW0;
            const float t = jlimit (0.0f, 1.0f, (float) (pos - fadeHold) / (float) jmax (1, fadeLen));
            return fadeW0 + (fadeW1 - fadeW0) * t;
        }
        float currentWeight() const { return fadeLeft > 0 ? weightAt (fadeTotal - fadeLeft) : (linked ? 1.0f : 0.0f); }
        void startFade (float w0, float w1, int hold, int len)
        {
            fadeW0 = w0; fadeW1 = w1; fadeHold = hold; fadeLen = jmax (1, len);
            fadeTotal = fadeLeft = hold + fadeLen;
        }
        std::atomic<bool> autoLinked { false };

        int quietSamples = 0, monoRun = 0;
        std::atomic<bool> wantStereo { true };
        bool frozen = false, lastPost = false;
        // "silenzio tra le parole": espansore sul segnale gia' pulito, rispetto al suo fondo di rumore residuo
        float gateEnv = 0.0f, gateDb = 0.0f, gateGain = 1.0f, floorDb = -90.0f, subMinDb = 200.0f;
        float floorHist[6] { -90.0f, -90.0f, -90.0f, -90.0f, -90.0f, -90.0f };
        int floorCount = 0, floorIndex = 0;

        void applyGate (AudioBuffer<float>& b, int nc, int n)
        {
            const float depth = gate->get() * 0.3f;   // 100% = fino a -30 dB
            if (depth < 0.1f) { gateDb = 0.0f; gateGain = 1.0f; return; }
            const float atk = (float) coef (1.0, sampleRate), rel = (float) coef (60.0, sampleRate);
            const float open = (float) coef (2.0, sampleRate), close = (float) coef (120.0, sampleRate);
            const int sub = (int) (0.5 * sampleRate);
            // inviluppo campione per campione; dB e guadagno ogni 16 campioni, guadagno interpolato in mezzo
            for (int i = 0; i < n;)
            {
                const int len = jmin (16, n - i, jmax (1, sub - floorCount));   // si spezza al cambio di finestra del fondo
                float envMin = 1.0e30f;
                for (int k = i; k < i + len; ++k)
                {
                    float lvl = 0.0f;
                    for (int c = 0; c < nc; ++c) lvl = jmax (lvl, std::abs (b.getSample (c, k)));
                    gateEnv = lvl + (lvl > gateEnv ? atk : rel) * (gateEnv - lvl);
                    envMin = jmin (envMin, gateEnv);
                }
                const float envDb = 20.0f * std::log10 (gateEnv + 1.0e-9f);
                // fondo = minimo degli ultimi 3 secondi (6 finestre da 0,5 s)
                subMinDb = jmin (subMinDb, 20.0f * std::log10 (envMin + 1.0e-9f));
                floorCount += len;
                if (floorCount >= sub)
                {
                    floorCount = 0;
                    floorHist[floorIndex] = subMinDb;
                    floorIndex = (floorIndex + 1) % 6;
                    subMinDb = 200.0f;
                    floorDb = *std::min_element (std::begin (floorHist), std::end (floorHist));
                }
                const float fl = jmin (floorDb, subMinDb);
                const float openAmt = jlimit (0.0f, 1.0f, (envDb - (fl + 8.0f)) / 10.0f);   // voce: almeno 8-18 dB sopra il fondo
                const float target = -(1.0f - openAmt) * depth;
                gateDb = target + std::pow (target > gateDb ? open : close, (float) len) * (gateDb - target);   // len passi in uno
                const float g1 = (float) fromDb (gateDb), dg = (g1 - gateGain) / (float) len;
                for (int c = 0; c < nc; ++c)
                {
                    auto* x = b.getWritePointer (c, i);
                    for (int k = 0; k < len; ++k) x[k] *= gateGain + dg * (float) (k + 1);
                }
                gateGain = g1;
                i += len;
            }
        }
        DenoiseChannel ch[2];
        double sampleRate = 48000.0;
        std::atomic<double> uiSampleRate { 48000.0 };   // copia letta da statusText() (thread dei messaggi)
        float lastLimit = -1.0f, reduction = 0.0f;
        float gainNow = -1.0f;   // guadagno di uscita in corso (-1 = da impostare al primo blocco)
    };
}
