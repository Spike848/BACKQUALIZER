#pragma once
// Restauro voce: rende "da studio" una voce registrata male (telefono, Zoom/Discord, microfono scadente, stanza con eco,
// audio distorto). Due passi:
//   1) riparazione del clipping (picchi tagliati ricostruiti con una curva che prosegue l'onda)
//   2) rete Restauro (VoiceNet.h): toglie rumore, eco e rimbombo, corregge il timbro e genera le frequenze che mancano
//      partendo dalle armoniche della voce stessa (e da un soffio per le consonanti). Guarda 20 ms avanti.
// Incluso da AuditionEffects.h (dopo VoiceDereverb.h).

#include "VoiceRestoreWeights.h"

namespace AuditionFx
{
    class VoiceRestore : public EffectBase
    {
    public:
        static constexpr int numBands = 27;
        static constexpr float bandHz[numBands] = { 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600,
                                                    2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };

        explicit VoiceRestore (const Info& i) : EffectBase (i)
        {
            algo    = addChoice ("algo", "Algoritmo", { "Studio (pulizia e timbro da studio)", "Naturale (timbro originale)",
                                                        "Delicata (un po' di ambiente)", "Solo ricostruzione (no pulizia)" }, 0);
            mix     = addFloat ("mix", "Mix", 0.0f, 100.0f, 100.0f, "%", 0);
            mixLow  = addFloat ("mixLow", "Mix bassi", 0.0f, 100.0f, 100.0f, "%", 0);
            mixMid  = addFloat ("mixMid", "Mix medi", 0.0f, 100.0f, 100.0f, "%", 0);
            mixHigh = addFloat ("mixHigh", "Mix alti", 0.0f, 100.0f, 100.0f, "%", 0);
            xLow    = addFloat ("xLow", "Incrocio bassi/medi", 60.0f, 1000.0f, 250.0f, "Hz", 0, 250.0f);
            xHigh   = addFloat ("xHigh", "Incrocio medi/alti", 1000.0f, 12000.0f, 4000.0f, "Hz", 0, 4000.0f);
            inGain  = addFloat ("inGain", "Guadagno di input", -24.0f, 24.0f, 0.0f, "dB", 1);
            outGain = addFloat ("gain", "Guadagno di output", -24.0f, 24.0f, 0.0f, "dB", 1);
            for (auto& v : specIn) v = -120.0f;
            for (auto& v : specOut) v = -120.0f;
        }

        /** rumore, eco, timbro da studio (richieste alla rete) e quanta pulizia applicare. */
        struct AlgoSet { float noise, room, tone, clean; };
        static AlgoSet algoSet (int a)
        {
            switch (a)
            {
                case 0:  return { 1.0f, 1.0f, 1.0f, 1.0f };    // Studio
                case 1:  return { 1.0f, 1.0f, 0.0f, 1.0f };    // Naturale
                case 2:  return { 1.0f, 1.0f, 0.0f, 0.65f };   // Delicata: resta circa -9 dB di ambiente
                default: return { 0.0f, 0.0f, 1.0f, 1.0f };    // Solo ricostruzione
            }
        }

        void prepareToPlay (double sr, int) override
        {
            if (core == nullptr) core = std::make_unique<VoiceNet::Restorer> (weights());
            sampleRate = sr; uiSampleRate = sr;
            core->reset(); stream.prepare (sr);
            Lc = jlimit (16, 120, (int) std::round (64.0 * sr / 48000.0));
            peakDecay = (float) std::exp (std::log (0.5) / (5.0 * sr));        // il livello del taglio si dimezza in 5 s
            for (auto& c : ch) c = {};
            for (auto* r : { inRamp, outRamp }) { r[0].reset(); r[1].reset(); }
            std::fill (std::begin (lastMix), std::end (lastMix), -1.0f); lastAlgo = -1;
            std::fill (std::begin (ltIn), std::end (ltIn), 0.0f); std::fill (std::begin (ltVoice), std::end (ltVoice), 0.0f);
            std::fill (std::begin (ltMade), std::end (ltMade), 0.0f); std::fill (std::begin (ltAll), std::end (ltAll), 0.0f); std::fill (std::begin (ltClean), std::end (ltClean), 0.0f);
            peakE = 0.0f; heard = 0; inPeak = 0.0f; hold = 1.0f; inHold = 0;
            ready = false; clipsFixed = 0; lowCut = gapStart = 0.0f; midGaps = 0; removed = 0.0f;
            setLatencySamples (Lc + stream.latency (VoiceNet::Restorer::delay()));
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            ScopedNoDenormals noDenormals;
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0 || core == nullptr) return;
            updateSettings();
            for (int c = 0; c < nc; ++c)
                for (auto* x = b.getWritePointer (c), *end = x + n; x != end; ++x)
                    if (! std::isfinite (*x)) *x = 0.0f;
            float loud = 0.0f;                                       // picco dell'ingresso: serve al tetto d'uscita
            for (int c = 0; c < nc; ++c) loud = jmax (loud, b.getMagnitude (c, 0, n));
            for (int c = 0; c < nc; ++c) for (auto* x = b.getWritePointer (c), *end = x + n; x != end; ++x) *x = declip (ch[c], *x, c == 0);
            stream.process (b.getWritePointer (0), nc > 1 ? b.getWritePointer (1) : nullptr, n, [this] (const float* xl, const float* xr, float* yl, float* yr)
            {
                core->process (xl, xr, yl, yr, xr != nullptr && std::memcmp (xl, xr, sizeof (float) * VoiceNet::hop) == 0);
                measure();
            });
            holdPeak (b, nc, n, loud);
            // la rete si adatta da sola al livello: il guadagno di input si applica dopo, cosi' uno scatto della manopola
            // non le sembra una voce rovinata da ricostruire (faceva un click)
            applyRamp (inRamp, b, nc, n, (float) fromDb (inGain->get()));
            applyRamp (outRamp, b, nc, n, (float) fromDb (outGain->get()));
        }

        String statusText() const
        {
            String s;
            const float fl = lowCut.load(), fh = gapStart.load();
            if (! ready.load()) s << "Sto ascoltando la voce (serve circa un secondo di parlato)... ";
            else
            {
                s << "Bassi " << (fl > 0 ? "ricostruiti sotto " + String (roundToInt (fl)) + " Hz" : String ("completi"));
                s << ", alti " << (fh > 0 ? "ricostruiti sopra " + String (fh / 1000.0f, 1) + " kHz" : String ("completi"));
                if (midGaps.load() > 0) s << ", " << midGaps.load() << (midGaps.load() == 1 ? " buco riempito" : " buchi riempiti") << " nei medi";
                s << ". Eco e rumore tolti: " << String (-removed.load(), 1) << " dB. ";
            }
            if (clipsFixed.load() > 0) s << "Picchi tagliati riparati: " << clipsFixed.load() << ". ";
            s << "Latenza " << String (getLatencySamples() * 1000.0 / jmax (1.0, uiSampleRate.load()), 1) << " ms.";
            return s;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterChoice* algo;
        AudioParameterFloat *mix, *mixLow, *mixMid, *mixHigh, *xLow, *xHigh, *inGain, *outGain;

        // per l'interfaccia: densita' spettrale per banda, in dB; zone rigenerate; dB tolti (negativo)
        std::array<std::atomic<float>, numBands> specIn, specOut;
        std::atomic<float> lowCut { 0.0f }, gapStart { 0.0f }, removed { 0.0f };
        std::atomic<int> midGaps { 0 }, clipsFixed { 0 };
        std::atomic<bool> ready { false };
        std::atomic<double> uiSampleRate { 48000.0 };

    private:
        struct Chan
        {
            std::array<float, 256> dc {};
            int64 n = 0, runStart = -1, pendS = -1, pendE = -1, pendAt = 0;
            float peak = 0.0f, prevX = 0.0f;
        };
        static std::shared_ptr<const VoiceNet::Weights> weights()
        {
            static std::mutex m; static std::weak_ptr<const VoiceNet::Weights> cache;
            const std::lock_guard<std::mutex> l (m);
            auto p = cache.lock();
            if (p == nullptr) { p = std::make_shared<const VoiceNet::Weights> (VoiceNet::restoreModel); cache = p; }
            return p;
        }

        // ---------------------------------------------------------------- riparazione del clipping
        float declip (Chan& c, float x, bool count)
        {
            const int64 i = c.n++;
            constexpr int mask = 255;
            c.dc[(size_t) (i & mask)] = x;
            const float ax = std::abs (x);
            c.peak = jmax (ax, c.peak * peakDecay);
            // picco tagliato: almeno 3 campioni identici in cima all'onda (il clipping digitale li lascia uguali)
            const bool flat = ax > 0.02f && ax >= 0.97f * c.peak && std::abs (x - c.prevX) <= 1.0e-6f + 1.0e-5f * ax && (x > 0) == (c.prevX > 0);
            c.prevX = x;
            if (flat)
            {
                if (c.runStart == -1) c.runStart = i - 1;
                if (c.runStart >= 0 && i - c.runStart > Lc - 10) c.runStart = -2;   // troppo lungo: non riparabile
            }
            else if (c.runStart != -1)
            {
                const int64 s = c.runStart, e = i - 1;
                c.runStart = -1;
                if (s >= 0 && e - s + 1 >= 3 && c.pendS < 0) { c.pendS = s; c.pendE = e; c.pendAt = i + 1; }
            }
            if (c.pendS >= 0 && i >= c.pendAt)
            {
                const int64 a = c.pendS - 1, z = c.pendE + 1;
                auto at = [&c] (int64 k) -> float& { return c.dc[(size_t) (k & 255)]; };
                const double y0 = at (a), y1 = at (z), m0 = at (a) - at (a - 1), m1 = at (z + 1) - at (z);
                const double L = (double) (z - a);
                for (int64 k = c.pendS; k <= c.pendE; ++k)
                {
                    const double t = (k - a) / L, t2 = t * t, t3 = t2 * t;
                    const double v = (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * m0 * L + (-2 * t3 + 3 * t2) * y1 + (t3 - t2) * m1 * L;
                    const float cl = at (k);
                    // la curva deve superare il livello tagliato, dallo stesso lato (al massimo il doppio)
                    if ((cl > 0 && v > cl) || (cl < 0 && v < cl)) at (k) = (float) jlimit (-2.0 * std::abs (cl), 2.0 * std::abs (cl), v);
                }
                c.pendS = -1;
                if (count) clipsFixed.fetch_add (1, std::memory_order_relaxed);
            }
            return c.dc[(size_t) ((i - Lc) & mask)];
        }

        /** Tolto un forte rimbombo la voce resta allo stesso volume medio, ma con picchi piu' alti: qui non superano mai -0,3 dBFS
            (o il picco dell'ingresso, se era piu' alto). Sotto quel livello il suono non viene toccato. */
        void holdPeak (AudioBuffer<float>& b, int nc, int n, float loud)
        {
            if (loud >= inPeak) { inPeak = loud; inHold = (int) (0.25 * sampleRate); }
            else if ((inHold -= n) < 0) inPeak = jmax (loud, inPeak * (float) std::exp (-n / (0.5 * sampleRate)));
            const float top = jmax (0.966f, inPeak * 1.0001f), back = 1.0f - (float) coef (150.0, sampleRate);
            for (int i = 0; i < n; ++i)
            {
                float a = 0.0f; for (int c = 0; c < nc; ++c) a = jmax (a, std::abs (b.getSample (c, i)));
                hold += (1.0f - hold) * back; if (hold > 0.99999f) hold = 1.0f;
                if (a * hold > top) hold = top / a;
                if (hold < 1.0f) for (int c = 0; c < nc; ++c) b.getWritePointer (c)[i] *= hold;
            }
        }

        /** Guadagno sfumato con due poli da 5 ms: partenza e arrivo senza spigoli. A valore fermo e' un semplice prodotto. */
        void applyRamp (GainRamp* r, AudioBuffer<float>& b, int nc, int n, float target)
        {
            const float k = (float) coef (5.0, sampleRate);
            for (int i = 0; i < n; ++i)
            {
                const float g = r[1].next (r[0].next (target, k), k);
                for (int c = 0; c < nc; ++c) b.getWritePointer (c)[i] *= g;
            }
        }

        void updateSettings()
        {
            if (const int a = algo->getIndex(); a != lastAlgo)
            {
                lastAlgo = a; const auto s = algoSet (a);
                core->task[0] = s.noise; core->task[1] = s.room; core->task[2] = s.tone;
                std::fill (std::begin (core->clean), std::end (core->clean), s.clean);
            }
            // confronto esatto dei sei valori (una chiave float unica perdeva le piccole variazioni)
            const float now[6] { mix->get(), mixLow->get(), mixMid->get(), mixHigh->get(), xLow->get(), xHigh->get() };
            if (std::equal (std::begin (now), std::end (now), std::begin (lastMix))) return;
            std::copy (std::begin (now), std::end (now), std::begin (lastMix));
            const float m = now[0] * 0.01f, ml = now[1] * 0.01f, mm = now[2] * 0.01f, mh = now[3] * 0.01f;
            const float l1 = std::log2 (now[4]), l2 = std::log2 (jmax (now[5], now[4] * 1.5f));
            auto step = [] (float t) { t = jlimit (0.0f, 1.0f, t); return t * t * (3.0f - 2.0f * t); };
            for (int k = 0; k < VoiceNet::bins; ++k)
            {
                const float lf = std::log2 (jmax (1.0f, binHz * (float) k));
                const float s1 = step ((lf - l1) * 2.0f + 0.5f), s2 = step ((lf - l2) * 2.0f + 0.5f);   // passaggi di mezza ottava
                core->wet[k] = m * (ml + (mm - ml) * s1 + (mh - mm) * s2);
            }
        }

        /** Spettri per il disegno e cosa la rete sta rigenerando, dal passo appena calcolato. */
        void measure()
        {
            const auto& f = VoiceDereverb::bandHz();
            float in[numBands], voice[numBands], made[numBands];
            int k = 0;
            for (int b = 0; b < numBands; ++b)
            {
                const float top = bandHz[b] * 1.1225f; float a = 0.0f, v = 0.0f, m = 0.0f, q = 0.0f; int n = 0;
                while (k < VoiceNet::bands && (f[(size_t) k] < top || n == 0)) { a += core->powIn[k]; v += core->powVoice[k]; m += core->powMade[k]; q += core->powClean[k]; ++n; ++k; }
                const float s = 1.0f / (524288.0f * (float) jmax (1, n));
                ltAll[b] += 0.01f * (a - ltAll[b]); ltClean[b] += 0.01f * (q - ltClean[b]);
                in[b] = a * s; voice[b] = v * s; made[b] = m * s;
                const float di = 10.0f * std::log10 (in[b] + 1.0e-14f), dn = 10.0f * std::log10 (voice[b] + made[b] + 1.0e-14f);
                specIn[(size_t) b] = specIn[(size_t) b].load() + 0.25f * (di - specIn[(size_t) b].load());
                specOut[(size_t) b] = specOut[(size_t) b].load() + 0.25f * (dn - specOut[(size_t) b].load());
            }
            // quanto e' stato tolto, senza il recupero di volume della rete (la mediana dei guadagni nelle bande della voce)
            float all = 0.0f, kept = 0.0f, up[11];
            for (int b = 0; b < numBands; ++b) { all += ltAll[b]; kept += ltClean[b]; }
            for (int b = 0; b < 11; ++b) up[b] = (ltClean[b + 9] + 1.0e-6f) / (ltAll[b + 9] + 1.0e-6f);
            std::nth_element (up, up + 5, up + 11);
            removed = all > 1.0e-3f ? jlimit (-60.0f, 0.0f, 10.0f * std::log10 ((kept + 1.0e-6f) / all / jmax (1.0f, up[5]))) : 0.0f;
            float e = 0.0f; for (int b = 5; b <= 20; ++b) e += voice[b];
            peakE = jmax (e, peakE * 0.9885f);                       // scende di 10 dB/s
            if (e < 1.0e-9f || e < peakE * 1.0e-3f) return;           // solo parlato
            const float a = jmax (1.0f / 400.0f, 1.0f / (float) ++heard);
            for (int b = 0; b < numBands; ++b) { ltIn[b] += a * (in[b] - ltIn[b]); ltVoice[b] += a * (voice[b] - ltVoice[b]); ltMade[b] += a * (made[b] - ltMade[b]); }
            if (heard < 120 || heard % 16 != 0) return;               // 0,6 s di parlato
            if (heard > 1000000) heard = 1000;
            float top = 0.0f; for (int b = 5; b <= 15; ++b) top = jmax (top, ltVoice[b] + ltMade[b]);
            auto rebuilt = [&] (int b) { return ltMade[b] > ltVoice[b] && ltMade[b] > top * 1.0e-6f; };
            int lo = 3; while (lo < 13 && rebuilt (lo)) ++lo;         // dai 100 Hz in su
            int hi = numBands - 2; while (hi > 13 && rebuilt (hi)) --hi;
            int gaps = 0; for (int b = jmax (lo, 8); b < hi; ++b) gaps += rebuilt (b) && ! rebuilt (b + 1) ? 1 : 0;
            lowCut = lo > 4 ? bandHz[lo - 1] * 1.1225f : 0.0f;
            gapStart = hi < numBands - 2 ? bandHz[hi + 1] / 1.1225f : 0.0f;
            midGaps = gaps; ready = true;
        }

        static constexpr float binHz = 48000.0f / (float) VoiceNet::fftN;
        std::unique_ptr<VoiceNet::Restorer> core; HopStream stream;
        std::array<Chan, 2> ch;
        double sampleRate = 48000.0; int Lc = 64, lastAlgo = -1;
        GainRamp inRamp[2], outRamp[2];
        float lastMix[6] { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f }, peakDecay = 0.99999f;
        float ltIn[numBands] {}, ltVoice[numBands] {}, ltMade[numBands] {}, ltAll[numBands] {}, ltClean[numBands] {}, peakE = 0.0f; int heard = 0;
        float inPeak = 0.0f, hold = 1.0f; int inHold = 0;
    };
}
