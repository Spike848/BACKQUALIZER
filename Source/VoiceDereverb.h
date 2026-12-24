#pragma once
// "Togli riverbero": toglie il riverbero dalla voce con 10 ms di ritardo (rete Voce, VoiceNet.h).
// Incluso da AuditionEffects.h prima di NoiseReduction.h.

#include "VoiceNet.h"
#include "VoiceNetWeights.h"
#include "SincResampler.h"

namespace AuditionFx
{
    /** Pesi della rete Voce, espansi una volta sola e condivisi da tutte le istanze (thread dei messaggi). */
    inline std::shared_ptr<const VoiceNet::Weights> voiceWeights()
    {
        static std::mutex m; static std::weak_ptr<const VoiceNet::Weights> cache;
        const std::lock_guard<std::mutex> l (m);
        auto p = cache.lock();
        if (p == nullptr) { p = std::make_shared<const VoiceNet::Weights> (VoiceNet::voiceModel); cache = p; }
        return p;
    }

    //==============================================================================
    /** Da blocchi e frequenza qualsiasi a passi stereo da 240 campioni a 48 kHz, e ritorno. */
    struct HopStream
    {
        static constexpr int G = VoiceNet::hop;
        void prepare (double sr)
        {
            rate = sr; same48 = std::abs (sr - 48000.0) < 0.5;
            prime = (int) std::ceil (G * sr / 48000.0) + (same48 ? 0 : 6 + (int) std::ceil (4.0 * sr / 48000.0));
            for (auto& c : lane)
            {
                for (auto* v : { &c.hostIn, &c.in48, &c.out48, &c.hostOut }) { v->clear(); v->reserve (32768); }
                c.hostOut.assign ((size_t) prime, 0.0f);
                if (! same48) { c.toModel.prepare (sr, 48000.0); c.fromModel.prepare (48000.0, sr); }
            }
            tmp.reserve (32768);
        }
        /** Latenza in campioni della scheda, dato il ritardo del calcolo a 48 kHz oltre al passo. Da chiamare subito dopo prepare:
            la conversione di ritorno parte un filo piu' avanti, cosi' il ritardo vero e' un numero intero di campioni. */
        int latency (int delay48)
        {
            const double conv = same48 ? 0.0 : SincResampler::halfFor (rate, 48000.0) + SincResampler::halfFor (48000.0, rate) * rate / 48000.0;
            const double exact = delay48 * rate / 48000.0 + conv; const int whole = (int) std::floor (exact + 1.0e-6);
            for (auto& c : lane) if (! same48) c.fromModel.pos = 1.0 + jmax (0.0, exact - whole) * 48000.0 / rate;
            return prime + whole;
        }
        /** f (inL, inR, outL, outR): un passo. r puo' essere nullptr. */
        template <class F> void process (float* l, float* r, int n, F&& f)
        {
            while (n > 0) { const int k = jmin (n, 4096); part (l, r, k, f); l += k; if (r != nullptr) r += k; n -= k; }
        }

    private:
        struct Lane { std::vector<float> hostIn, in48, out48, hostOut; SincResampler toModel, fromModel; };
        static void take (std::vector<float>& v, int k) { v.erase (v.begin(), v.begin() + jmin (k, (int) v.size())); }
        template <class F> void part (float* l, float* r, int n, F& f)
        {
            const int nc = r != nullptr ? 2 : 1; float* io[2] = { l, r };
            for (int c = 0; c < nc; ++c)
            {
                auto& q = lane[c];
                if (same48) { q.in48.insert (q.in48.end(), io[c], io[c] + n); continue; }
                q.hostIn.insert (q.hostIn.end(), io[c], io[c] + n);
                convert (q.toModel, rate / 48000.0, q.hostIn, q.in48);
            }
            float y[2][G];
            while (lane[0].in48.size() >= (size_t) G)
            {
                f (lane[0].in48.data(), nc == 2 ? lane[1].in48.data() : nullptr, y[0], nc == 2 ? y[1] : nullptr);
                for (int c = 0; c < nc; ++c) { auto& q = lane[c]; auto& to = same48 ? q.hostOut : q.out48; to.insert (to.end(), y[c], y[c] + G); take (q.in48, G); }
            }
            for (int c = 0; c < nc; ++c)
            {
                auto& q = lane[c];
                if (! same48) convert (q.fromModel, 48000.0 / rate, q.out48, q.hostOut);
                const int k = jmin (n, (int) q.hostOut.size());
                std::copy (q.hostOut.begin(), q.hostOut.begin() + k, io[c]); std::fill (io[c] + k, io[c] + n, 0.0f); take (q.hostOut, k);
            }
        }
        void convert (SincResampler& s, double ratio, std::vector<float>& from, std::vector<float>& to)
        {
            const int m = (int) std::floor ((double) ((int) from.size() - 4) / ratio);
            if (m <= 0) return;
            tmp.resize ((size_t) m); const int used = s.process (ratio, from.data(), tmp.data(), m);
            to.insert (to.end(), tmp.begin(), tmp.end()); take (from, used);
        }
        Lane lane[2]; std::vector<float> tmp; double rate = 48000.0; bool same48 = true; int prime = G;
    };

    //==============================================================================
    class VoiceDereverb : public EffectBase
    {
    public:
        explicit VoiceDereverb (const Info& i) : EffectBase (i)
        {
            amount  = addFloat ("amount", juce::String (u8"Quantit\u00e0"), 0.0f, 100.0f, 85.0f, "%", 0);
            low     = addFloat ("low",  "Rimbombo", 0.0f, 100.0f, 100.0f, "%", 0);
            mid     = addFloat ("mid",  "Stanza",   0.0f, 100.0f, 100.0f, "%", 0);
            high    = addFloat ("high", "Scia degli alti", 0.0f, 100.0f, 100.0f, "%", 0);
            listen  = addBool ("listen", "Ascolta cosa viene tolto", false);
            outGain = addFloat ("gain", "Guadagno di output", -12.0f, 12.0f, 0.0f, "dB", 1);
            for (auto& g : shown) g = 1.0f;
        }

        static constexpr float lowHz = 250.0f, highHz = 4000.0f;   // confini delle tre zone
        /** Dalla manopola alla parte di riverbero tolta: 50% = -12 dB, 85% = -33 dB, 100% = tutto. */
        static float depthOf (float percent) { const float k = 1.0f - jlimit (0.0f, 1.0f, percent * 0.01f); return 1.0f - k * k; }

        void prepareToPlay (double sr, int) override
        {
            if (core == nullptr) core = std::make_unique<VoiceNet::Cleaner> (voiceWeights());
            bandHz();
            core->reset(); stream.prepare (sr); rate = sr;
            const int lat = stream.latency (VoiceNet::Cleaner::delay());
            setLatencySamples (lat);
            for (auto& d : dry) d.assign ((size_t) lat, 0.0f);
            dryPos = 0; gainNow = -1.0f; listenNow = listenMid = listen->get() ? 1.0f : 0.0f; reduction = 0.0f; meterA = 0.0f;
            for (auto& g : shown) g = 1.0f;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            if (core == nullptr) return;
            for (int at = 0; at < b.getNumSamples(); at += 4096)
            {
                float* p[2] = { b.getWritePointer (0, at), b.getNumChannels() > 1 ? b.getWritePointer (1, at) : nullptr };
                run (p, p[1] != nullptr ? 2 : 1, jmin (4096, b.getNumSamples() - at));
            }
        }

        /** Frequenza al centro di ogni banda della rete. */
        static const std::array<float, VoiceNet::bands>& bandHz()
        {
            static const auto f = [] { std::array<float, VoiceNet::bands> a {}; const auto w = voiceWeights(); for (int k = 0; k < VoiceNet::bands; ++k) a[(size_t) k] = jmax (12.0f, 23.4375f * 0.5f * (float) (w->edge[(size_t) k] + w->edge[(size_t) k + 1] - 1)); return a; }();
            return f;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *amount, *low, *mid, *high, *outGain;
        AudioParameterBool* listen;
        std::array<std::atomic<float>, VoiceNet::bands> shown;   // quanto passa per banda, ammorbidito: solo per il disegno

    private:
        static float over (float ratio) { const float t = jlimit (0.0f, 1.0f, 0.5f + std::log2 (jmax (1.0e-3f, ratio))); return t * t * (3.0f - 2.0f * t); }
        void updateZones()
        {
            const float v[4] = { amount->get(), low->get(), mid->get(), high->get() };
            if (std::equal (v, v + 4, last)) return;
            std::copy (v, v + 4, last);
            const auto& f = bandHz();
            for (int k = 0; k < VoiceNet::bands; ++k)
            {
                // passaggio morbido tra le zone, un'ottava in tutto
                const float l = 1.0f - over (f[(size_t) k] / lowHz), h = over (f[(size_t) k] / highHz), m = 1.0f - l - h;
                core->amount[k] = depthOf (v[0] * (l * v[1] + m * v[2] + h * v[3]) * 0.01f);
            }
        }
        void run (float* const* p, int nc, int n)
        {
            ScopedNoDenormals noDenormals;
            double eIn = 0.0, eOut = 0.0;
            updateZones();
            // asciutto ritardato: serve all'ascolto di quello che viene tolto e alla misura
            const int D = (int) dry[0].size();
            for (int c = 0; c < nc; ++c)
            {
                int q = dryPos;
                for (int i = 0; i < n; ++i)
                {
                    float& x = p[c][i]; if (! std::isfinite (x)) x = 0.0f;
                    work[c][i] = dry[c][(size_t) q]; dry[c][(size_t) q] = x; if (++q >= D) q = 0;
                    eIn += (double) work[c][i] * work[c][i];
                }
            }
            dryPos = (dryPos + n) % D;
            stream.process (p[0], nc > 1 ? p[1] : nullptr, n, [this] (const float* xl, const float* xr, float* yl, float* yr)
            {
                core->process (xl, xr, yl, yr, xr != nullptr && std::memcmp (xl, xr, sizeof (float) * VoiceNet::hop) == 0);
                for (int k = 0; k < VoiceNet::bands; ++k)
                {
                    const float g = core->gainNow[k], s = shown[(size_t) k].load (std::memory_order_relaxed);
                    shown[(size_t) k].store (s + 0.08f * (g - s), std::memory_order_relaxed);
                }
            });
            const float gT = (float) fromDb (outGain->get()), kg = (float) coef (6.0, rate), lT = listen->get() ? 1.0f : 0.0f;
            if (gainNow < 0.0f) gainNow = gainMid = gT;
            for (int i = 0; i < n; ++i)
            {
                gainMid = gT + kg * (gainMid - gT); gainNow = gainMid + kg * (gainNow - gainMid);
                listenMid = lT + kg * (listenMid - lT); listenNow = listenMid + kg * (listenNow - listenMid);
                for (int c = 0; c < nc; ++c) { const float wet = p[c][i]; eOut += (double) wet * wet; p[c][i] = (wet + listenNow * (work[c][i] - 2.0f * wet)) * gainNow; }
            }
            if (std::abs (listenNow - lT) + std::abs (listenMid - lT) < 1.0e-5f) listenNow = listenMid = lT;
            if (std::abs (gainNow - gT) + std::abs (gainMid - gT) < 1.0e-6f) gainNow = gainMid = gT;
            const float k = 1.0f - std::exp (-(float) n / (0.15f * (float) rate));
            const float now = eIn > 1.0e-9 * n ? (float) jlimit (-40.0, 0.0, 10.0 * std::log10 ((eOut + 1.0e-12) / eIn)) : 0.0f;
            reduction += k * (now - reduction);
            meterA = reduction > -0.02f ? 0.0f : reduction;
        }

        std::unique_ptr<VoiceNet::Cleaner> core; HopStream stream; float work[2][4096] {};
        std::vector<float> dry[2]; int dryPos = 0; double rate = 48000.0;
        float gainNow = -1.0f, gainMid = -1.0f, listenNow = 0.0f, listenMid = 0.0f, reduction = 0.0f, last[4] { -1.0f, -1.0f, -1.0f, -1.0f };
    };
}
