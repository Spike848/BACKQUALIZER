#pragma once
// Riduzione del rumore con reti neurali: RNNoise (xiph, BSD) e DeepFilterNet (Rikorose, MIT/Apache).
// Entrambi lavorano a 48 kHz in blocchi da 480 campioni (10 ms): qui si converte da/verso la frequenza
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
        int delay() const override { return BQ_DEEPFILTER_DELAY; }

        DFState* st = nullptr;
    };
   #endif

    //==============================================================================
    /** Un canale: conversione di frequenza, blocchi fissi da 480, ritorno alla frequenza della scheda. */
    struct DenoiseChannel
    {
        std::unique_ptr<DenoiseEngine> engines[2];   // 0 = DeepFilterNet, 1 = RNNoise
        // ritardo aggiunto al motore piu' veloce: cambiando motore la latenza (e l'allineamento con le altre tracce) non cambia
        std::vector<float> pad[2];
        std::vector<float> hostIn, in48, out48, hostOut, tmp;
        LagrangeInterpolator toModel, fromModel;

        /** offset48: campioni (a 48 kHz) di sfasamento del blocco da 480. Canali e tracce diversi completano il
            loro blocco in momenti diversi, cosi' il calcolo pesante non cade tutto nello stesso blocco audio.
            Il ritardo totale non cambia: il margine iniziale si accorcia della stessa quantita'. */
        void prepare (double sr, int primeSamples, int commonDelay, int offset48 = 0)
        {
            for (int e = 0; e < 2; ++e)
            {
                const auto padSize = (size_t) (engines[e] != nullptr ? juce::jmax (0, commonDelay - engines[e]->delay()) : commonDelay);
                pad[e].reserve (padSize + 960);   // niente allocazioni nel thread audio
                pad[e].assign (padSize, 0.0f);
            }
            for (auto* v : { &hostIn, &in48, &out48, &hostOut, &tmp }) { v->clear(); v->reserve (32768); }
            const int offsetHost = (int) std::lround (offset48 * sr / 48000.0);
            hostOut.assign ((size_t) juce::jmax (0, primeSamples - offsetHost), 0.0f);
            in48.assign ((size_t) offset48, 0.0f);
            toModel.reset();
            fromModel.reset();
            rate = sr;
        }

        static void take (std::vector<float>& v, int n) { v.erase (v.begin(), v.begin() + n); }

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
                    const int used = toModel.process (ratio, hostIn.data(), tmp.data(), m, (int) hostIn.size(), 0);
                    in48.insert (in48.end(), tmp.begin(), tmp.end());
                    take (hostIn, jmin (used, (int) hostIn.size()));
                }
            }

            int e = mode;
            if (engines[e] == nullptr) e = 1 - mode;
            auto* eng = engines[e].get();
            float frame[480];
            while (in48.size() >= 480)
            {
                if (eng != nullptr) eng->process (in48.data(), frame);
                else std::copy (in48.begin(), in48.begin() + 480, frame);
                auto& p = pad[e];
                if (p.empty()) out48.insert (out48.end(), frame, frame + 480);
                else
                {
                    p.insert (p.end(), frame, frame + 480);
                    out48.insert (out48.end(), p.begin(), p.begin() + 480);
                    take (p, 480);
                }
                take (in48, 480);
            }

            if (same) { hostOut.insert (hostOut.end(), out48.begin(), out48.end()); out48.clear(); }
            else
            {
                const double ratio = 48000.0 / rate;
                const int m = (int) std::floor ((double) ((int) out48.size() - 4) / ratio);
                if (m > 0)
                {
                    tmp.resize ((size_t) m);
                    const int used = fromModel.process (ratio, out48.data(), tmp.data(), m, (int) out48.size(), 0);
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
    };

    //==============================================================================
    // Riduzione rumore (DeepFilterNet / RNNoise)
    //==============================================================================
    class NoiseReduction : public EffectBase
    {
    public:
        explicit NoiseReduction (const Info& i) : EffectBase (i)
        {
            mode      = addChoice ("engine", "Motore", { "DeepFilterNet (qualita' migliore)", "RNNoise (leggero)" }, 0);
            intensity = addChoice ("intensity", "Intensita'", { "Leggera (fino a -6 dB)", "Media (fino a -12 dB)", "Forte (fino a -18 dB)",
                                                                "Molto forte (fino a -30 dB)", "Massima" }, 1);
            channels  = addChoice ("channels", "Canali", { "Stereo", "Mono (meta' CPU, per un microfono)" }, 0);
            outGain   = addFloat ("gain", "Guadagno di output", -12.0f, 12.0f, 0.0f, "dB", 1);
        }

        static float limitFor (int index)
        {
            const float lim[] = { 6.0f, 12.0f, 18.0f, 30.0f, 100.0f };
            return lim[jlimit (0, 4, index)];
        }

        static bool hasDeepFilter() { return BQ_HAVE_DEEPFILTER != 0; }
        static bool hasRNNoise()    { return BQ_HAVE_RNNOISE != 0; }

        bool isAvailable() const { return hasDeepFilter() || hasRNNoise(); }

        String statusText() const
        {
            if (! isAvailable()) return "Motori di riduzione del rumore non inclusi in questa versione: l'audio passa invariato.";
            String s;
            const int m = mode->getIndex();
            if (m == 0 && ! hasDeepFilter()) s << "DeepFilterNet non disponibile: uso RNNoise. ";
            if (m == 1 && ! hasRNNoise())    s << "RNNoise non disponibile: uso DeepFilterNet. ";
            s << "Latenza " << String (getLatencySamples() * 1000.0 / jmax (1.0, sampleRate), 1) << " ms. "
              << "Funziona a 48 kHz: a frequenze diverse l'audio viene convertito.";
            return s;
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            quietSamples = 0;
            frozen = false;
            // i modelli si creano qui (thread dei messaggi), mai nel thread audio
            for ([[maybe_unused]] auto& c : ch)
            {
               #if BQ_HAVE_DEEPFILTER
                if (c.engines[0] == nullptr) { auto e = std::make_unique<DeepFilterEngine>(); if (e->ok()) c.engines[0] = std::move (e); }
               #endif
               #if BQ_HAVE_RNNOISE
                if (c.engines[1] == nullptr) { auto e = std::make_unique<RNNoiseEngine>(); if (e->ok()) c.engines[1] = std::move (e); }
               #endif
            }
            int engineDelay = 0;
            for (auto& e : ch[0].engines) if (e != nullptr) engineDelay = jmax (engineDelay, e->delay());
            // margine: un blocco da 480 a 48 kHz (piu' i campioni dell'interpolazione) nella frequenza della scheda
            // con conversione: anche i campioni trattenuti dagli interpolatori (4 in ingresso, 4 a 48 kHz in uscita)
            const int prime = (int) std::ceil (480.0 * sr / 48000.0)
                            + (std::abs (sr - 48000.0) < 0.5 ? 0 : 4 + (int) std::ceil (4.0 * sr / 48000.0) + 2);
            // sfasamenti 0 / 160 / 320 campioni a 48 kHz (interi anche a 44,1, 88,2 e 96 kHz: L e R restano allineati
            // al campione); a frequenze dove non sono interi non si sfasa
            const bool exact = std::abs (160.0 * sr / 48000.0 - std::round (160.0 * sr / 48000.0)) < 1.0e-9;
            static std::atomic<int> instanceCounter { 0 };
            const int base = instanceCounter++;
            for (int c = 0; c < 2; ++c)
                ch[c].prepare (sr, prime, engineDelay, exact ? ((base * 2 + c) % 3) * 160 : 0);
            // + 4: le due conversioni di frequenza (interpolazione di Lagrange) ritardano di 2 campioni ciascuna
            setLatencySamples (prime + (int) std::round (engineDelay * sr / 48000.0) + (std::abs (sr - 48000.0) < 0.5 ? 0 : 4));
            lastLimit = -1.0f;
            reduction = 0.0f;
        }

        void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (! isAvailable() || n == 0) return;
            const float lim = limitFor (intensity->getIndex());
            if (lim != lastLimit)
            {
                lastLimit = lim;
                for (auto& c : ch) for (auto& e : c.engines) if (e != nullptr) e->setAttenuationLimit (lim);
            }
            const int m = mode->getIndex();
            const bool mono = channels->getIndex() == 1 || nc < 2;

            // silenzio in ingresso (sotto -120 dBFS) da piu' della latenza: tutto cio' che e' in coda e' gia' silenzio,
            // quindi si "congela" il motore e si esce silenzio senza calcolare nulla. Al ritorno del segnale si
            // riparte dallo stesso stato: ritardo e allineamento restano identici.
            float peak = 0.0f;
            for (int c = 0; c < nc; ++c) peak = jmax (peak, b.getMagnitude (c, 0, n));
            quietSamples = peak < 1.0e-6f ? jmin (quietSamples + n, 1 << 30) : 0;   // -120 dBFS
            if (freezeWhenSilent && quietSamples > getLatencySamples() + (int) (0.1 * sampleRate))
            {
                b.clear();
                frozen = true;
                meterA = reduction;
                return;
            }
            frozen = false;

            double inE = 0.0, outE = 0.0;
            for (int c = 0; c < nc; ++c) for (int i = 0; i < n; ++i) inE += (double) b.getSample (c, i) * b.getSample (c, i);

            if (mono)
            {
                auto* l = b.getWritePointer (0);
                if (nc > 1) { auto* r = b.getReadPointer (1); for (int i = 0; i < n; ++i) l[i] = 0.5f * (l[i] + r[i]); }
                ch[0].process (l, n, m);
                if (nc > 1) b.copyFrom (1, 0, l, n);
            }
            else
                for (int c = 0; c < nc; ++c) ch[c].process (b.getWritePointer (c), n, m);

            b.applyGain ((float) fromDb (outGain->get()));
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
        AudioParameterFloat* outGain;
        bool freezeWhenSilent = true;   // solo per i test
        bool isFrozen() const { return frozen; }

    private:
        int quietSamples = 0;
        bool frozen = false;
        DenoiseChannel ch[2];
        double sampleRate = 48000.0;
        float lastLimit = -1.0f, reduction = 0.0f;
    };
}
