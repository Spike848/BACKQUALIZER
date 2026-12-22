#pragma once
#include <complex>
// Restauro voce: rende "da studio" una voce registrata male (telefono, Zoom/Discord, microfono scadente, stanza con eco,
// audio distorto). Catena, tutta automatica:
//   1) riparazione del clipping (picchi tagliati ricostruiti con una curva che prosegue l'onda)
//   2) rumore di fondo tolto da DeepFilterNet (rete neurale, la stessa della Riduzione rumore)
//   3) eco della stanza tolta (stima continua del tempo di riverbero, sottrazione della coda)
//   4) ricostruzione delle frequenze mancanti: si misura a lungo termine quali bande mancano rispetto al profilo di una
//      voce ripresa da vicino in studio, poi
//        - bassi: rigenerati dalla voce stessa (le differenze tra armoniche vicine ricreano fondamentale e prime armoniche)
//        - medi e alti: struttura armonica copiata dalle bande vicine (spostamenti di multipli di 4 bin: fase coerente),
//          al livello previsto per quella bocca in quel momento (anche le "s" diventano piu' brillanti)
//        - buchi stretti dei codec riempiti
//   5) timbro da studio: equalizzazione lenta verso il profilo di riferimento (solo algoritmo Studio)
//   6) Mix generale e per bande (bassi/medi/alti) tra originale e restaurato
// Incluso da AuditionEffects.h (dopo NoiseReduction.h).

namespace AuditionFx
{
    class VoiceRestore : public EffectBase
    {
    public:
        static constexpr int numBands = 27;
        static constexpr float bandHz[numBands] = { 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600,
                                                    2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
        // densita' spettrale (per Hz) di una voce parlata ripresa da vicino in studio, relativa a 1 kHz: media di voci
        // registrate in camera anecoica a 48 kHz (dataset EARS), smussata; sotto i 160 Hz voci maschili (sotto la
        // fondamentale i bassi non si ricreano comunque)
        static constexpr float densDb[numBands] = { -12, -6, 0, 5, 8, 10, 11, 9.5f, 7.5f, 7, 6.5f, 3.5f, 0, 0, -1.5f, -4.5f,
                                                    -9, -12.5f, -15.5f, -18.5f, -19.5f, -18.5f, -17.5f, -21, -28.5f, -36, -45 };
        // "suono da studio": un filo di calore, presenza e aria in piu'
        static constexpr float flavourDb[numBands] = { 0, 0, 0, 0, 1, 1, 1, 0.5f, 0, 0, 0, 0, 0, 0, 0, 0,
                                                       0, 1, 1.5f, 1.5f, 1, 0.5f, 0.5f, 1, 1.5f, 1, 0 };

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
            for (auto& inf : infos()) if (inf.kind == Kind::denoise) nr = std::make_unique<NoiseReduction> (inf);
            for (auto& v : specIn) v = -120.0f;
            for (auto& v : specOut) v = -120.0f;
        }

        struct AlgoSet { int nrIntensity; float nrMix, derevFloorDb, fill, eq; };
        static AlgoSet algoSet (int a)
        {
            switch (a)
            {
                case 0:  return { 3, 1.0f, -18.0f, 1.0f, 0.6f };   // Studio (DeepFilterNet fino a -30 dB: misurato meglio di "Massima")
                case 1:  return { 3, 1.0f, -15.0f, 1.0f, 0.0f };    // Naturale
                case 2:  return { 1, 1.0f, -6.0f, 0.8f, 0.0f };     // Delicata
                default: return { 3, 0.0f, 0.0f, 1.0f, 0.6f };     // Solo ricostruzione
            }
        }

        void prepareToPlay (double sr, int bs) override
        {
            sampleRate = sr;
            uiSampleRate = sr;
            nr->setRateAndBufferSizeDetails (sr, bs);
            nr->prepareToPlay (sr, bs);
            lastAlgo = -1;
            applyAlgo();
            nrLat = jmax (0, nr->getLatencySamples());
            order = 10 + (sr > 70000.0 ? 1 : 0) + (sr > 140000.0 ? 1 : 0);
            N = 1 << order; H = N / 4; bins = N / 2 + 1;
            hopSec = H / sr;
            fft = std::make_unique<dsp::FFT> (order);
            win.resize ((size_t) N);
            for (int i = 0; i < N; ++i) win[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
            pitchDec = jmax (1, (int) std::round (sampleRate / 12000.0));
            pitchTauMin = (int) std::floor (sampleRate / pitchDec / 420.0);
            pitchTauMax = (int) std::ceil (sampleRate / pitchDec / 58.0);
            pitchLen = pitchTauMax * 2 + 160;
            Lc = jlimit (16, 120, (int) std::round (64.0 * sr / 48000.0));
            wetBuf.setSize (2, maxChunk);
            int dsz = 1; while (dsz < nrLat + 64) dsz <<= 1;
            dryMask = dsz - 1;
            tdFrames = jmax (2, (int) std::round (0.04 / hopSec));
            // solo per le prove: BQ_RV="soglia,larghezza,forzaT60"
            {
                auto t = StringArray::fromTokens (SystemStats::getEnvironmentVariable ("BQ_RV", ""), ",", "");
                if (t.size() >= 2) { rvTh = t[0].getFloatValue(); rvW = t[1].getFloatValue(); }
                if (t.size() >= 3) rvForce = t[2].getFloatValue();
                holeTh = (float) SystemStats::getEnvironmentVariable ("BQ_HOLE_TH", "0.01").getDoubleValue();
                holeFill = (float) SystemStats::getEnvironmentVariable ("BQ_HOLE_FILL", "0.1").getDoubleValue();
                dbgOff = SystemStats::getEnvironmentVariable ("BQ_VRDBG", "0").getIntValue();   // 1 buchi stretti, 2 buchi, 4 bassi, 8 EQ, 16 recupero bassi, 32 stato in piu'
            }
            peakDecay = (float) std::exp (std::log (0.5) / (5.0 * sr));        // il livello del taglio si dimezza in 5 s
            ltAlpha = (float) (hopSec / 4.0);                                   // medie a lungo termine: circa 4 s di parlato
            emaxDecay = std::pow (10.0, -hopSec);                               // picco di energia: scende di 10 dB/s
            // tabelle per bin
            binHz.resize ((size_t) bins); tk.resize ((size_t) bins); eqLo.resize ((size_t) bins); eqFr.resize ((size_t) bins); mixW.resize ((size_t) bins);
            for (int k = 0; k < bins; ++k)
            {
                const double f = k * sr / N;
                binHz[(size_t) k] = (float) f;
                tk[(size_t) k] = templateDensityDb (jmax (20.0, f));
                const double lf = std::log2 (jlimit (50.0, 20000.0, f) / 50.0);
                int lo = 0; while (lo < numBands - 2 && std::log2 (bandHz[lo + 1] / 50.0) < lf) ++lo;
                const double a = std::log2 (bandHz[lo] / 50.0), z = std::log2 (bandHz[lo + 1] / 50.0);
                eqLo[(size_t) k] = lo;
                eqFr[(size_t) k] = (float) jlimit (0.0, 1.0, (lf - a) / (z - a));
            }
            for (int b = 0; b < numBands; ++b)
            {
                const double c = bandHz[b];
                bandA[b] = jlimit (1, bins - 1, (int) std::floor (c * std::pow (2.0, -1.0 / 6.0) * N / sr));
                bandZ[b] = jlimit (bandA[b] + 1, bins, (int) std::ceil (c * std::pow (2.0, 1.0 / 6.0) * N / sr));
                bandValid[b] = c < 0.45 * sr;
            }
            for (auto& c : ch) prepareChan (c);
            std::fill (std::begin (lastMix), std::end (lastMix), -1.0f);
            for (auto* r : { inRamp, outRamp }) { r[0].reset(); r[1].reset(); }
            selW = algoSet (algo->getIndex()).nrMix;
            setLatencySamples (Lc + nrLat + N);
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            ScopedNoDenormals noDenormals;
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0) return;
            for (int c = 0; c < nc; ++c)
                for (auto* x = b.getWritePointer (c), *end = x + n; x != end; ++x)
                    if (! std::isfinite (*x)) *x = 0.0f;
            for (int pos = 0; pos < n; pos += maxChunk)
                processChunk (b, nc, pos, jmin (maxChunk, n - pos));
        }

        String statusText() const
        {
            String s;
            const float fl = lowCut.load(), fh = gapStart.load();
            if (! ready.load()) s << "Sto ascoltando la voce (serve circa un secondo di parlato)... ";
            else
            {
                s << "Bassi " << (fl > 0 ? "ricostruiti sotto " + String (roundToInt (fl)) + " Hz" : String ("completi"));
                s << ", alti " << (fh > 0 ? "ricostruiti sopra " + String (fh >= 1000 ? String (fh / 1000.0f, 1) + " kHz" : String (roundToInt (fh)) + " Hz")
                                          : String ("completi"));
                if (midGaps.load() > 0) s << ", " << midGaps.load() << (midGaps.load() == 1 ? " buco" : " buchi") << " nei medi riempit" << (midGaps.load() == 1 ? "o" : "i");
                s << ". Eco: " << String (t60.load(), 2) << " s. ";
            }
            if (clipsFixed.load() > 0) s << "Picchi tagliati riparati: " << clipsFixed.load() << ". ";
            s << "Latenza " << String (getLatencySamples() * 1000.0 / jmax (1.0, uiSampleRate.load()), 1) << " ms.";
            if (dbgOff & 32)
            {
                const auto& c = ch[0];
                s << " [LR miss " << (int) c.lowsMissing << " T";
                for (int b = 0; b < lrN; ++b) s << " " << String (c.lrT[(size_t) b], 1);
                s << " | lv";
                for (int a = 0; a < lrA; ++a) s << " " << String (10.0f * std::log10 (c.anLt[(size_t) a] + 1.0e-20f), 1);
                s << " | snr";
                for (int a = 0; a < lrN; ++a) s << " " << String (10.0f * std::log10 ((c.anLt[(size_t) a] + 1.0e-20f) / (jmin (c.anNfC[(size_t) a], c.anNfP[(size_t) a]) + 1.0e-20f)), 1);
                s << " | lowBin " << c.lowBin << " f0 " << String (c.f0Lt, 0);
                s << "]";
            }
            return s;
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterChoice* algo;
        AudioParameterFloat *mix, *mixLow, *mixMid, *mixHigh, *xLow, *xHigh, *inGain, *outGain;

        // per l'interfaccia (canale sinistro): densita' spettrale per banda, in dB
        std::array<std::atomic<float>, numBands> specIn, specOut;
        std::atomic<float> lowCut { 0.0f }, gapStart { 0.0f }, t60 { 0.0f };
        std::atomic<int> midGaps { 0 }, clipsFixed { 0 };
        std::atomic<bool> ready { false };
        std::array<std::atomic<int>, 16> f0Hist {};   // solo per i test: istogramma della fondamentale (passi da 25 Hz)
        std::atomic<double> uiSampleRate { 48000.0 };
        NoiseReduction* denoiser() { return nr.get(); }

    private:
        static constexpr int maxChunk = 4096, maxGaps = 6, t60Groups = 6, t60Win = 14, t60Cands = 48;

        struct Biquad
        {
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            float process (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
            void set (double sr, double f, double q, bool high)
            {
                const double w = MathConstants<double>::twoPi * jlimit (5.0, 0.45 * sr, f) / sr, al = std::sin (w) / (2.0 * q), cw = std::cos (w);
                const double a0 = 1.0 + al;
                if (high) { b0 = (1.0 + cw) * 0.5 / a0; b1 = -(1.0 + cw) / a0; }
                else      { b0 = (1.0 - cw) * 0.5 / a0; b1 = (1.0 - cw) / a0; }
                b2 = b0; a1 = -2.0 * cw / a0; a2 = (1.0 - al) / a0;
            }
            void setBand (double sr, double f, double q)   // passa-banda, 0 dB al centro
            {
                const double w = MathConstants<double>::twoPi * f / sr, al = std::sin (w) / (2.0 * q), cw = std::cos (w), a0 = 1.0 + al;
                b0 = al / a0; b1 = 0.0; b2 = -al / a0; a1 = -2.0 * cw / a0; a2 = (1.0 - al) / a0;
            }
            void setPeak (double sr, double f, double q, double db)
            {
                const double A = std::pow (10.0, db / 40.0), w = MathConstants<double>::twoPi * f / sr, al = std::sin (w) / (2.0 * q), cw = std::cos (w);
                const double a0 = 1.0 + al / A;
                b0 = (1.0 + al * A) / a0; b1 = -2.0 * cw / a0; b2 = (1.0 - al * A) / a0; a1 = b1; a2 = (1.0 - al / A) / a0;
            }
            double magDb (double sr, double f) const
            {
                const std::complex<double> z = std::polar (1.0, -MathConstants<double>::twoPi * f / sr), zz = z * z;
                return 20.0 * std::log10 (std::abs ((b0 + b1 * z + b2 * zz) / (1.0 + a1 * z + a2 * zz)) + 1.0e-30);
            }
        };
        static constexpr int lrA = 14, lrN = 8, lrOrd = 4;   // analisi 50 Hz..1 kHz a terzi d'ottava; recupero 50..250 Hz

        struct Gap { int a = 0, b = 0; bool top = false; };

        struct Chan
        {
            // riparazione del clipping
            std::array<float, 256> dc {};
            int64 n = 0, runStart = -1, pendS = -1, pendE = -1, pendAt = 0;
            float peak = 0.0f, prevX = 0.0f;
            // ritardo dell'originale (pari al denoiser)
            std::vector<float> dry;
            int dryW = 0;
            // STFT
            std::vector<float> psLong, inW, inD, inG, fifoW, fifoD, fifoG, fifoOut, ola, fw, fd, fg, ac, P, ps, hist, gPrev, lt, env, pref, scratch;
            std::vector<float> psD, ltD, nfDC, nfDP;   // lo stesso sull'originale (prima del denoiser, che "muta" le pause)
            int fill = 0, histPos = 0, nfCnt = 0;
            int64 frames = 0, nAct = 0;
            double emax = 0.0, eAvg = 0.0;
            // rigenerazione dei bassi
            Biquad sH1, sH2, sL1, gH1;
            double dcX = 0, dcY = 0;
            std::vector<double> cum;
            // stato dell'analisi
            std::array<std::array<float, t60Win>, t60Groups> gHist {};
            std::array<float, t60Groups> gFloor {};
            float t60 = 0.3f, fillFade = 0.0f;
            std::array<float, t60Cands> cand {};
            int numCand = 0, candPos = 0;
            float slope = 0.0f;
            std::vector<float> pb;   // voce sottocampionata per la fondamentale
            int pbPos = 0, decN = 0; float decAcc = 0.0f;
            std::array<float, 7> f0r {}; int f0p = 0, f0n = 0;
            int lowBin = 0;   // 0 = bassi completi
            std::array<Gap, maxGaps> gaps {};
            int numGaps = 0;
            std::array<float, numBands> lto {}, eqT {}, eqC {};
            uint32 rng = 12345u;
            // recupero dei bassi attenuati (nel tempo, a terzi d'ottava: la STFT e' troppo larga per i bassi)
            std::array<Biquad, lrA * lrOrd> an {};
            std::array<double, lrA> anAcc {};
            std::array<float, lrA> anSm {}, anLt {}, anNfC {}, anNfP {};
            std::array<Biquad, lrN> lrEq {};
            std::array<float, lrN> lrT {}, lrC {};
            bool lowsMissing = false;
            float f0Lt = 0.0f;   // fondamentale tipica della voce (media lenta in ottave delle stime sicure)
        };

        void prepareChan (Chan& c)
        {
            c.dc.fill (0.0f); c.n = 0; c.runStart = c.pendS = c.pendE = -1; c.pendAt = 0; c.peak = c.prevX = 0.0f;
            c.dry.assign ((size_t) dryMask + 1, 0.0f); c.dryW = 0;
            for (auto* v : { &c.inW, &c.inD, &c.inG, &c.ola }) v->assign ((size_t) N, 0.0f);
            for (auto* v : { &c.fifoW, &c.fifoD, &c.fifoG, &c.fifoOut }) v->assign ((size_t) H, 0.0f);
            for (auto* v : { &c.fw, &c.fd, &c.fg }) v->assign ((size_t) N * 2, 0.0f);
            for (auto* v : { &c.psLong, &c.P, &c.ps, &c.gPrev, &c.lt, &c.env, &c.pref, &c.scratch }) v->assign ((size_t) bins + 2, 0.0f);
            std::fill (c.gPrev.begin(), c.gPrev.end(), 1.0f);
            for (auto* v : { &c.psD, &c.ltD }) v->assign ((size_t) bins + 2, 0.0f);
            for (auto* v : { &c.nfDC, &c.nfDP }) v->assign ((size_t) bins + 2, 1.0e30f);
            c.nfCnt = 0;
            c.hist.assign ((size_t) (tdFrames + 1) * (size_t) bins, 0.0f);
            c.fill = 0; c.histPos = 0; c.frames = c.nAct = 0; c.emax = 0.0; c.eAvg = 0.0;
            for (auto* q : { &c.sH1, &c.sH2, &c.sL1, &c.gH1 }) { q->z1 = q->z2 = 0.0; }
            c.gH1.set (sampleRate, 30.0, 0.707, true);
            c.dcX = c.dcY = 0.0;
            c.cum.assign ((size_t) bins + 2, 0.0);
            for (auto& g : c.gHist) g.fill (-200.0f);
            c.gFloor.fill (-200.0f);
            c.t60 = 0.3f; c.fillFade = 0.0f; c.numCand = c.candPos = 0; c.slope = 0.0f;
            c.ac.assign ((size_t) pitchLen * 2 + 8, 0.0f);
            c.pb.assign ((size_t) pitchLen, 0.0f); c.pbPos = 0; c.decN = 0; c.decAcc = 0.0f; c.f0p = c.f0n = 0; c.lowBin = 0; c.numGaps = 0;
            c.lto.fill (0.0f); c.eqT.fill (0.0f); c.eqC.fill (0.0f);
            for (int a = 0; a < lrA * lrOrd; ++a) { c.an[(size_t) a] = {}; c.an[(size_t) a].setBand (sampleRate, bandHz[a / lrOrd], 4.32); }
            c.anAcc.fill (0.0); c.anSm.fill (0.0f); c.anLt.fill (0.0f); c.anNfC.fill (1.0e30f); c.anNfP.fill (1.0e30f);
            for (auto& q : c.lrEq) q = {};
            c.lrT.fill (0.0f); c.lrC.fill (0.0f); c.lowsMissing = false; c.f0Lt = 0.0f;
        }

        /** Densita' spettrale (per Hz) del profilo voce, in dB relativi. */
        static float templateDensityDb (double f)
        {
            const double lf = std::log2 (jlimit (50.0, 20000.0, f) / 50.0);
            int lo = 0; while (lo < numBands - 2 && std::log2 (bandHz[lo + 1] / 50.0) < lf) ++lo;
            const double a = std::log2 (bandHz[lo] / 50.0), z = std::log2 (bandHz[lo + 1] / 50.0);
            const double t = jlimit (0.0, 1.0, (lf - a) / (z - a));
            double v = densDb[lo] + (densDb[lo + 1] - densDb[lo]) * t;
            if (f > 20000.0) v -= 30.0 * std::log2 (f / 20000.0);
            if (f < 50.0) v -= 12.0 * std::log2 (50.0 / f);
            return (float) v;
        }

        void applyAlgo()
        {
            const int a = algo->getIndex();
            if (a == lastAlgo) return;
            lastAlgo = a;
            const int want = algoSet (a).nrIntensity;
            if (nr->intensity->getIndex() != want) *nr->intensity = want;
        }

        // ---------------------------------------------------------------- riparazione del clipping
        float declip (Chan& c, float x)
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
                clipsFixed.fetch_add (1, std::memory_order_relaxed);
            }
            return c.dc[(size_t) ((i - Lc) & mask)];
        }

        // ---------------------------------------------------------------- bassi rigenerati: sorgente nel tempo
        // la banda appena sopra il taglio, al quadrato: le differenze tra armoniche vicine ricreano fondamentale e prime
        // armoniche, a tempo con la voce. Il livello e la forma si decidono nella STFT (frame).
        float lowGen (Chan& c, float w)
        {
            if (c.lowBin <= 0) return 0.0f;
            const float s = c.sL1.process (c.sH2.process (c.sH1.process (w)));
            const double sq = (double) s * s;
            const double hp = sq - c.dcX + 0.9995 * c.dcY; c.dcX = sq; c.dcY = hp;
            return c.gH1.process ((float) hp);
        }

        void setLowGen (Chan& c, int lowBin)
        {
            c.lowBin = lowBin;
            if (lowBin <= 0) return;
            const double fl = binHz[(size_t) lowBin], top = jmin (2.5 * fl, 1500.0);
            c.sH1.set (sampleRate, fl, 0.541, true); c.sH2.set (sampleRate, fl, 1.307, true);
            c.sL1.set (sampleRate, top, 0.707, false);
        }

        // ---------------------------------------------------------------- blocchi
        void processChunk (AudioBuffer<float>& b, int nc, int pos, int n)
        {
            applyAlgo();
            const auto as = algoSet (lastAlgo);
            const float gi = (float) fromDb (inGain->get()), go = (float) fromDb (outGain->get());
            const bool linked = nc < 2 || std::memcmp (b.getReadPointer (0, pos), b.getReadPointer (1, pos), sizeof (float) * (size_t) n) == 0;
            const int np = linked ? 1 : 2;
            if (linked != wasLinked)
            {
                if (! linked) ch[1] = ch[0];   // il destro riparte dallo stato del sinistro (stesso flusso fino a qui)
                wasLinked = linked;
            }
            applyRamp (inRamp, b, nc, pos, n, gi);   // dopo il confronto L = R, che guarda l'ingresso originale
            for (int c = 0; c < nc; ++c)
            {
                auto* x = b.getWritePointer (c, pos);
                auto* w = wetBuf.getWritePointer (c);
                if (c < np) for (int i = 0; i < n; ++i) x[i] = declip (ch[c], x[i]);
                else std::copy (b.getReadPointer (0, pos), b.getReadPointer (0, pos) + n, x);
                std::copy (x, x + n, w);
            }
            {
                float* ptrs[2] = { wetBuf.getWritePointer (0), wetBuf.getWritePointer (jmin (1, nc - 1)) };
                AudioBuffer<float> view (ptrs, nc, n);
                MidiBuffer m;
                nr->processBlock (view, m);
            }
            if (const int l = jmax (0, nr->getLatencySamples()); l != nrLat && l <= dryMask - 64)
            {
                nrLat = l;
                latencyPoster.post (Lc + nrLat + N);
            }
            const double selStep = 1.0 / (0.05 * sampleRate);
            updateMixWeights();
            double sw = selW;
            for (int c = 0; c < np; ++c)
            {
                auto& C = ch[c];
                auto* x = b.getWritePointer (c, pos);
                const auto* w = wetBuf.getReadPointer (c);
                sw = selW;
                for (int i = 0; i < n; ++i)
                {
                    C.dry[(size_t) (C.dryW & dryMask)] = x[i];
                    const float dry = C.dry[(size_t) ((C.dryW - nrLat) & dryMask)];
                    ++C.dryW;
                    sw += jlimit (-selStep, selStep, (double) as.nrMix - sw);
                    float wet = (float) (sw * w[i] + (1.0 - sw) * dry);
                    for (int a = 0; a < lrA; ++a)
                    {
                        float v = wet;
                        for (int o = 0; o < lrOrd; ++o) v = C.an[(size_t) (a * lrOrd + o)].process (v);
                        C.anAcc[(size_t) a] += (double) v * v;
                    }
                    for (int bb = 0; bb < lrN; ++bb) wet = C.lrEq[(size_t) bb].process (wet);
                    C.fifoG[(size_t) C.fill] = lowGen (C, wet);
                    C.decAcc += wet;
                    if (++C.decN == pitchDec) { C.pb[(size_t) C.pbPos] = C.decAcc; C.pbPos = (C.pbPos + 1) % pitchLen; C.decN = 0; C.decAcc = 0.0f; }
                    C.fifoW[(size_t) C.fill] = wet;
                    C.fifoD[(size_t) C.fill] = dry;
                    x[i] = C.fifoOut[(size_t) C.fill];
                    if (++C.fill == H) { frame (C, c == 0, as); C.fill = 0; }
                }
            }
            selW = sw;
            if (np == 1 && nc == 2) std::copy (b.getReadPointer (0, pos), b.getReadPointer (0, pos) + n, b.getWritePointer (1, pos));
            applyRamp (outRamp, b, nc, pos, n, go);
        }

        /** Guadagno sfumato con due poli da 5 ms: partenza e arrivo senza spigoli. A valore fermo e' un semplice prodotto. */
        void applyRamp (GainRamp* r, AudioBuffer<float>& b, int nc, int pos, int n, float target)
        {
            const float k = (float) coef (5.0, sampleRate);
            for (int i = 0; i < n; ++i)
            {
                const float g = r[1].next (r[0].next (target, k), k);
                for (int c = 0; c < nc; ++c) b.getWritePointer (c)[pos + i] *= g;
            }
        }

        void updateMixWeights()
        {
            // confronto esatto dei sei valori (una chiave float unica perdeva le piccole variazioni)
            const float now[6] { mix->get(), mixLow->get(), mixMid->get(), mixHigh->get(), xLow->get(), xHigh->get() };
            if (std::equal (std::begin (now), std::end (now), std::begin (lastMix))) return;
            std::copy (std::begin (now), std::end (now), std::begin (lastMix));
            const float m = mix->get() * 0.01f, ml = mixLow->get() * 0.01f, mm = mixMid->get() * 0.01f, mh = mixHigh->get() * 0.01f;
            const float l1 = std::log2 (xLow->get()), l2 = std::log2 (jmax (xHigh->get(), xLow->get() * 1.5f));
            auto step = [] (float t) { t = jlimit (0.0f, 1.0f, t); return t * t * (3.0f - 2.0f * t); };
            for (int k = 0; k < bins; ++k)
            {
                const float lf = std::log2 (jmax (1.0f, binHz[(size_t) k]));
                const float s1 = step ((lf - l1) * 2.0f + 0.5f), s2 = step ((lf - l2) * 2.0f + 0.5f);   // passaggi di mezza ottava
                mixW[(size_t) k] = m * (ml + (mm - ml) * s1 + (mh - mm) * s2);
            }
        }

        // ---------------------------------------------------------------- un passo della STFT
        void frame (Chan& c, bool meters, const AlgoSet& as)
        {
            std::move (c.inW.begin() + H, c.inW.end(), c.inW.begin());
            std::copy (c.fifoW.begin(), c.fifoW.end(), c.inW.end() - H);
            std::move (c.inD.begin() + H, c.inD.end(), c.inD.begin());
            std::copy (c.fifoD.begin(), c.fifoD.end(), c.inD.end() - H);
            std::move (c.inG.begin() + H, c.inG.end(), c.inG.begin());
            std::copy (c.fifoG.begin(), c.fifoG.end(), c.inG.end() - H);
            auto* W = c.fw.data();
            auto* D = c.fd.data();
            for (int i = 0; i < N; ++i) { W[i] = c.inW[(size_t) i] * win[(size_t) i]; D[i] = c.inD[(size_t) i] * win[(size_t) i]; }
            std::fill (W + N, W + 2 * N, 0.0f);
            std::fill (D + N, D + 2 * N, 0.0f);
            fft->performRealOnlyForwardTransform (W, true);
            fft->performRealOnlyForwardTransform (D, true);
            auto* P = c.P.data();
            double E = 0.0;
            const int k150 = binOf (150.0), k6k = binOf (6000.0);
            for (int k = 0; k < bins; ++k)
            {
                P[k] = W[2 * k] * W[2 * k] + W[2 * k + 1] * W[2 * k + 1];
                if (k >= k150 && k <= k6k) E += P[k];
            }
            ++c.frames;
            c.emax = jmax (E, c.emax * emaxDecay);
            const bool active = E > 1.0e-9 * N && E > c.emax * 1.0e-4;
            trackT60 (c, P);
            for (int k = 0; k < bins; ++k) c.psLong[(size_t) k] += 0.15f * (P[k] - c.psLong[(size_t) k]);   // circa 35 ms
            c.eAvg += 0.15 * (E - c.eAvg);
            // fondo di rumore per bin dell'originale (minimi dello spettro smussato su ~1,5 s): serve a non scambiare il rumore per voce
            {
                const int kN = jmin (bins, binOf (1100.0));
                const float a = jmax (ltAlpha, 1.0f / (float) (c.nAct + 1));
                for (int k = 0; k < kN; ++k)
                {
                    const float pd = D[2 * k] * D[2 * k] + D[2 * k + 1] * D[2 * k + 1];
                    c.psD[(size_t) k] += 0.15f * (pd - c.psD[(size_t) k]);
                    c.nfDC[(size_t) k] = jmin (c.nfDC[(size_t) k], c.psD[(size_t) k]);
                    if (active) c.ltD[(size_t) k] += a * (pd - c.ltD[(size_t) k]);
                }
            }
            // bande basse misurate nel tempo: livello a lungo termine (parlato) e fondo di rumore (minimi su ~1,5 s)
            for (int a = 0; a < lrA; ++a)
            {
                const float e = (float) (c.anAcc[(size_t) a] / H);
                c.anAcc[(size_t) a] = 0.0;
                c.anSm[(size_t) a] += 0.15f * (e - c.anSm[(size_t) a]);
                c.anNfC[(size_t) a] = jmin (c.anNfC[(size_t) a], c.anSm[(size_t) a]);
                if (active) c.anLt[(size_t) a] += jmax (ltAlpha, 1.0f / (float) (c.nAct + 1)) * (e - c.anLt[(size_t) a]);
            }
            if (++c.nfCnt >= (int) std::round (1.5 / hopSec))
            {
                c.anNfP = c.anNfC; c.anNfC = c.anSm;
                std::copy (c.nfDC.begin(), c.nfDC.end(), c.nfDP.begin());
                std::copy (c.psD.begin(), c.psD.end(), c.nfDC.begin());
                c.nfCnt = 0;
            }
            {
                const float amt = c.fillFade * as.fill * ((dbgOff & 16) ? 0.0f : 1.0f);
                for (int b = 0; b < lrN; ++b)
                {
                    const float t = c.lrT[(size_t) b] * amt, old = c.lrC[(size_t) b];
                    c.lrC[(size_t) b] += 0.1f * (t - old);
                    if (std::abs (c.lrC[(size_t) b] - old) > 0.005f || (t == 0.0f && old != 0.0f && std::abs (old) < 0.01f))
                    {
                        if (std::abs (c.lrC[(size_t) b]) < 0.01f) c.lrC[(size_t) b] = 0.0f;
                        c.lrEq[(size_t) b].setPeak (sampleRate, bandHz[b], lrQ, c.lrC[(size_t) b]);
                    }
                }
            }

            // statistiche a lungo termine (solo parlato)
            if (active)
            {
                ++c.nAct;
                const float a = jmax (ltAlpha, 1.0f / (float) c.nAct);
                for (int k = 0; k < bins; ++k) c.lt[(size_t) k] += a * (P[k] - c.lt[(size_t) k]);
            }
            const int64 minAct = (int64) std::round (0.6 / hopSec);   // 0,6 s di parlato bastano per una prima stima (poi si affina)
            if (c.nAct >= minAct && (c.frames % 16 == 0 || c.nAct == minAct)) detectGaps (c);
            if (c.nAct >= minAct) c.fillFade = jmin (1.0f, c.fillFade + (float) (hopSec / 0.3));
            if (meters) ready = c.nAct >= minAct;

            // 1) eco: coda del riverbero stimata dal passato e sottratta
            {
                for (int k = 0; k < bins; ++k) c.ps[(size_t) k] = 0.6f * c.ps[(size_t) k] + 0.4f * P[k];
                const int old = (c.histPos + 1) % (tdFrames + 1);   // il piu' vecchio = tdFrames passi fa
                std::copy (c.ps.begin(), c.ps.begin() + bins, c.hist.begin() + (ptrdiff_t) c.histPos * bins);
                const float* R = c.hist.data() + (size_t) old * (size_t) bins;
                c.histPos = old;
                if (rvForce > 0.0f) c.t60 = rvForce;
                const float w60 = jlimit (0.0f, 1.0f, (c.t60 - rvTh) / rvW);
                if (as.derevFloorDb < 0.0f && w60 > 0.0f && c.frames > tdFrames)
                {
                    const float gmin = (float) fromDb (as.derevFloorDb * w60);
                    const float decay = std::pow (10.0f, -6.0f * (float) (tdFrames * hopSec) / jmax (0.1f, c.t60));
                    auto* g = c.scratch.data();
                    for (int k = 0; k < bins; ++k)
                    {
                        const float G = jlimit (gmin, 1.0f, 1.0f - decay * R[k] / (P[k] + 1.0e-20f));
                        g[k] = 0.5f * (G + c.gPrev[(size_t) k]);
                        c.gPrev[(size_t) k] = G;
                    }
                    for (int k = 0; k < bins; ++k)
                    {
                        const float gg = k == 0 || k == bins - 1 ? g[k] : 0.25f * g[k - 1] + 0.5f * g[k] + 0.25f * g[k + 1];
                        W[2 * k] *= gg; W[2 * k + 1] *= gg; P[k] *= gg * gg;
                    }
                }
            }

            // 2) frequenze mancanti
            const float fillAmt = c.fillFade * as.fill;
            // 2a) dove la voce vera c'e' ancora, solo attenuata (filtri morbidi di microfoni e linee), si riporta su
            //     lei stessa: e' l'originale, non una ricostruzione. Solo se resta ben sopra il fondo di rumore
            //     (fatto nel tempo, prima della STFT: vedi lowRestoreUpdate)
            if (fillAmt > 0.0f && active)
            {
                // inviluppo smussato (larghezza proporzionale alla frequenza) per "sbiancare" la sorgente copiata
                auto* S = c.cum.data();   // somme cumulative (in double: in float i bassi coprirebbero gli alti)
                double run = 0.0;
                for (int k = 0; k < bins; ++k) { S[k] = run; run += P[k]; }
                S[bins] = run;
                for (int k = 0; k < bins; ++k)
                {
                    const int w = jmax (2, k / 10), a = jmax (0, k - w), z = jmin (bins, k + w + 1);
                    c.env[(size_t) k] = (float) ((S[z] - S[a]) / (z - a)) + 1.0e-20f;
                }
                for (int gi = 0; gi < ((dbgOff & 2) ? 0 : c.numGaps); ++gi)
                {
                    const auto& gp = c.gaps[(size_t) gi];
                    const int a = gp.a, z = gp.b;
                    const int m = jmax (3, a / 8);
                    double lo = 0.0; for (int k = a - m; k < a; ++k) lo += P[k];
                    lo /= m;
                    const int kLo = a - m / 2 - 1;
                    double hi = 0.0; int kHi = -1;
                    if (! gp.top)
                    {
                        const int mh = jmax (3, z / 8);
                        for (int k = z + 1; k <= jmin (bins - 1, z + mh); ++k) hi += P[k];
                        hi /= mh; kHi = jmin (bins - 1, z + mh / 2 + 1);
                    }
                    // pendenza della voce sotto il buco rispetto al profilo: se e' piu' brillante (o piu' scura) del
                    // profilo, lo e' anche sopra. Media su ~50 ms, meta' dell'effetto, al massimo +-10 dB
                    double slopeOct = 0.0;
                    if (gp.top && a > 16)
                    {
                        auto devAt = [&] (int k0, int k1) { double s = 0; for (int k = k0; k < k1; ++k) s += 10.0 * std::log10 (P[k] + 1.0e-20) - tk[(size_t) k]; return s / jmax (1, k1 - k0); };
                        const int q = a / 2;
                        const double d = devAt (a - q / 2, a) - devAt (q, q + q / 2);   // circa una ottava tra i centri
                        c.slope += 0.1f * ((float) jlimit (-20.0, 20.0, d) - c.slope);
                        slopeOct = c.slope * 0.5;
                    }
                    int Wd = 4 * jmax (1, (a / 2) / 4);
                    while (Wd > a - 2) Wd -= 4;
                    if (Wd < 4) continue;
                    for (int j = a; j <= z; ++j)
                    {
                        // livello previsto: dal bordo sotto (e, se c'e', dal bordo sopra) seguendo il profilo voce
                        double pred = lo * std::pow (10.0, (tk[(size_t) j] - tk[(size_t) kLo] + jlimit (-10.0, 10.0, slopeOct * std::log2 ((double) j / a))) / 10.0);
                        if (kHi > 0)
                        {
                            const double ph = hi * std::pow (10.0, (tk[(size_t) j] - tk[(size_t) kHi]) / 10.0);
                            const double t = (double) (j - a + 1) / (double) (z - a + 2);
                            pred = std::exp ((1.0 - t) * std::log (pred + 1.0e-30) + t * std::log (ph + 1.0e-30));
                        }
                        const double add = pred - P[j];   // si aggiunge solo quanto manca
                        if (add <= 0.0) continue;
                        int s = j - Wd;
                        while (s >= a) s -= Wd;
                        if (s < 1) continue;
                        const float sc = (float) std::sqrt (add / c.env[(size_t) s]) * fillAmt;
                        W[2 * j] += W[2 * s] * sc;
                        W[2 * j + 1] += W[2 * s + 1] * sc;
                    }
                }
                // bassi: la sorgente rigenerata (fg) portata al livello previsto, ottava per ottava
                if (c.lowBin > 0 && ! (dbgOff & 4))
                {
                    auto* G = c.fg.data();
                    for (int i = 0; i < N; ++i) G[i] = c.inG[(size_t) i] * win[(size_t) i];
                    std::fill (G + N, G + 2 * N, 0.0f);
                    fft->performRealOnlyForwardTransform (G, true);
                    const int e = c.lowBin, m = jmax (3, e / 2);
                    double ref = 0.0; for (int k = e; k < jmin (bins, e + m); ++k) ref += P[k];
                    ref /= m;
                    const int kRef = e + m / 2;
                    // fondamentale: YIN sulla voce sottocampionata a ~12 kHz (ultimi ~43 ms): la periodicita' c'e' anche
                    // quando la fondamentale e' stata tagliata (telefono)
                    float tauF = 0.0f, dmin = 1.0f;
                    {
                        const int L = pitchLen, Wn = L - pitchTauMax - 1;
                        float* xs = c.ac.data();
                        for (int i = 0; i < L; ++i) xs[i] = c.pb[(size_t) ((c.pbPos + i) % L)];
                        float* d = xs + L;
                        double acc = 0.0;
                        d[0] = 1.0f;
                        int tSel = -1;
                        for (int t = 1; t <= pitchTauMax; ++t)
                        {
                            double s = 0.0;
                            for (int j = 0; j < Wn; ++j) { const float q = xs[L - Wn - 1 + j] - xs[L - Wn - 1 + j - t]; s += (double) q * q; }
                            acc += s;
                            d[t] = acc > 0.0 ? (float) (s * t / acc) : 1.0f;
                        }
                        for (int t = pitchTauMin; t <= pitchTauMax; ++t)
                            if (d[t] < 0.25f) { while (t + 1 <= pitchTauMax && d[t + 1] < d[t]) ++t; tSel = t; break; }
                        if (tSel < 0) { tSel = pitchTauMin; for (int t = pitchTauMin; t <= pitchTauMax; ++t) if (d[t] < d[tSel]) tSel = t; }
                        dmin = d[tSel];
                        tauF = (float) tSel;
                        if (tSel > pitchTauMin && tSel < pitchTauMax)
                        {
                            const float a0 = d[tSel - 1], a1 = d[tSel], a2 = d[tSel + 1], den = a0 - 2 * a1 + a2;
                            if (den > 1.0e-9f) tauF += jlimit (-0.5f, 0.5f, 0.5f * (a0 - a2) / den);
                        }
                    }
                    double f0 = tauF > 0 ? sampleRate / pitchDec / tauF : 0.0;
                    const double best = 1.0 - dmin;
                    // mediana delle ultime stime sicure: niente salti d'ottava isolati
                    if (best > 0.5 && f0 > 0.0) { c.f0r[(size_t) c.f0p] = (float) f0; c.f0p = (c.f0p + 1) % 7; c.f0n = jmin (7, c.f0n + 1); }
                    if (best > 0.7 && f0 > 0.0) c.f0Lt = c.f0Lt <= 0.0f ? (float) f0 : c.f0Lt * std::pow ((float) f0 / c.f0Lt, 0.01f);
                    if (c.f0n >= 3)
                    {
                        float tmp[7]; std::copy (c.f0r.begin(), c.f0r.begin() + c.f0n, tmp);
                        std::nth_element (tmp, tmp + c.f0n / 2, tmp + c.f0n);
                        f0 = tmp[c.f0n / 2];
                    }
                    const int kf = jmax (1, (int) std::round (f0 * N / sampleRate));
                    if (meters) { const int hb = best > 0.6 ? jlimit (0, 15, (int) (f0 / 25.0)) : 0; f0Hist[(size_t) hb].fetch_add (1, std::memory_order_relaxed); }
                    const int kMinGen = jmax (binOf (40.0), (int) std::floor (kf * kMinF));   // sotto la fondamentale non c'e' voce
                    double prevScale = -1.0;
                    for (int hiK = e; hiK > kMinGen; hiK /= 2)
                    {
                        const int loK = jmax (kMinGen, hiK / 2);
                        double need = 0.0, have = 0.0;
                        for (int j = loK; j < hiK; ++j)
                        {
                            // zona della fondamentale (fino a 2,6 volte): nelle voci vere e' circa 5 dB sopra il profilo medio
                            const double fb = j <= kf * 2.6 ? 3.16 : 1.0;
                            const double pred = fb * ref * std::pow (10.0, (tk[(size_t) j] - tk[(size_t) kRef]) / 10.0);
                            need += jmax (0.0, pred - (double) P[j]);
                            have += (double) G[2 * j] * G[2 * j] + (double) G[2 * j + 1] * G[2 * j + 1];
                        }
                        double scl = std::sqrt (need / (have + 1.0e-30));
                        if (prevScale >= 0.0) scl = jmin (scl, prevScale * 4.0);   // salti di livello limitati tra ottave vicine
                        prevScale = scl;
                        const float sf = (float) scl * fillAmt;   // il livello previsto basta: niente porta sulle vocali (toglieva i bassi a meta' sillabe)
                        for (int j = loK; j < hiK; ++j) { W[2 * j] += G[2 * j] * sf; W[2 * j + 1] += G[2 * j + 1] * sf; }
                    }
                }
                // buchi stretti lasciati dai codec (sopra 1 kHz): un bin che sparisce mentre la voce intorno continua
                // (energia del frame stabile) viene riempito al livello che aveva di recente, con fase casuale
                const int kTopFill = c.numGaps > 0 && c.gaps[0].top ? c.gaps[0].a : bins - 2;
                if (E > 0.5 * c.eAvg)
                    for (int k = binOf (1000.0); k < ((dbgOff & 1) ? 0 : kTopFill); ++k)
                    {
                        const float ref = jmin (c.psLong[(size_t) k], 3.0f * c.env[(size_t) k]);
                        if (P[k] < holeTh * ref)
                        {
                            c.rng = c.rng * 1664525u + 1013904223u;
                            const float ph = (float) (c.rng >> 8) * (MathConstants<float>::twoPi / 16777216.0f);
                            const float mag = std::sqrt (holeFill * ref) * fillAmt;
                            W[2 * k] += mag * std::cos (ph); W[2 * k + 1] += mag * std::sin (ph);
                        }
                    }
            }

            // 3) timbro da studio: EQ lenta verso il profilo
            if (active)
            {
                for (int b = 0; b < numBands; ++b)
                {
                    double s = 0.0;
                    for (int k = bandA[b]; k < bandZ[b]; ++k) s += W[2 * k] * W[2 * k] + W[2 * k + 1] * W[2 * k + 1];
                    s /= (bandZ[b] - bandA[b]);
                    const float a = jmax (ltAlpha, 1.0f / (float) jmax ((int64) 1, c.nAct));
                    c.lto[(size_t) b] += a * ((float) s - c.lto[(size_t) b]);
                }
                if (c.frames % 16 == 0) updateEq (c);
            }
            const float eqStr = (dbgOff & 8) ? 0.0f : as.eq * c.fillFade;
            for (int b = 0; b < numBands; ++b) c.eqC[(size_t) b] += 0.02f * (c.eqT[(size_t) b] * eqStr - c.eqC[(size_t) b]);
            for (int k = 0; k < bins; ++k)
            {
                const int lo = eqLo[(size_t) k];
                const float db = c.eqC[(size_t) lo] + (c.eqC[(size_t) lo + 1] - c.eqC[(size_t) lo]) * eqFr[(size_t) k];
                const float g = std::pow (10.0f, db * 0.05f);
                W[2 * k] *= g; W[2 * k + 1] *= g;
            }

            if (meters)
                for (int b = 0; b < numBands; ++b)
                {
                    double si = 0.0, so = 0.0;
                    for (int k = bandA[b]; k < bandZ[b]; ++k)
                    {
                        si += D[2 * k] * D[2 * k] + D[2 * k + 1] * D[2 * k + 1];
                        so += W[2 * k] * W[2 * k] + W[2 * k + 1] * W[2 * k + 1];
                    }
                    const float cnt = (float) (bandZ[b] - bandA[b]) * (float) N * (float) N * 0.25f;
                    const float di = 10.0f * std::log10 ((float) si / cnt + 1.0e-14f), dout = 10.0f * std::log10 ((float) so / cnt + 1.0e-14f);
                    specIn[(size_t) b] = specIn[(size_t) b].load() + 0.25f * (di - specIn[(size_t) b].load());
                    specOut[(size_t) b] = specOut[(size_t) b].load() + 0.25f * (dout - specOut[(size_t) b].load());
                }

            // 4) mix con l'originale (per bande) e ritorno nel tempo
            for (int k = 0; k < bins; ++k)
            {
                const float m = mixW[(size_t) k];
                W[2 * k] = m * W[2 * k] + (1.0f - m) * D[2 * k];
                W[2 * k + 1] = m * W[2 * k + 1] + (1.0f - m) * D[2 * k + 1];
            }
            fft->performRealOnlyInverseTransform (W);
            for (int i = 0; i < N; ++i) c.ola[(size_t) i] += W[i] * win[(size_t) i] * 0.5f;
            std::copy (c.ola.begin(), c.ola.begin() + H, c.fifoOut.begin());
            std::move (c.ola.begin() + H, c.ola.end(), c.ola.begin());
            std::fill (c.ola.end() - H, c.ola.end(), 0.0f);
        }

        int binOf (double hz) const { return jlimit (0, bins - 1, (int) std::round (hz * N / sampleRate)); }

        // ---------------------------------------------------------------- tempo di riverbero (cieco)
        void trackT60 (Chan& c, const float* P)
        {
            static constexpr double edges[t60Groups + 1] = { 250, 500, 1000, 2000, 4000, 8000, 16000 };
            for (int gi = 0; gi < t60Groups; ++gi)
            {
                const int a = binOf (edges[gi]), z = jmin (bins - 1, binOf (edges[gi + 1]));
                if (z <= a) continue;
                double s = 0; for (int k = a; k < z; ++k) s += P[k];
                const float d = 10.0f * std::log10 ((float) s + 1.0e-20f);
                auto& h = c.gHist[(size_t) gi];
                std::move (h.begin() + 1, h.end(), h.begin());
                h[t60Win - 1] = d;
                auto& fl = c.gFloor[(size_t) gi];
                fl = fl < -190.0f ? d : jmin (d, fl + 0.02f);   // minimo che risale piano (circa 4 dB/s)
                // discesa libera (dopo la fine di un suono): la coda scende al ritmo del riverbero. Si salta l'inizio
                // (il suono diretto che si spegne) e si misura la pendenza sugli ultimi 10 passi
                bool mono = true;
                for (int i = 1; i < t60Win; ++i) mono = mono && h[(size_t) i] <= h[(size_t) i - 1] + 0.5f;
                const float drop = h[t60Win - 11] - h[t60Win - 1];
                if (mono && drop > 5.0f && h[t60Win - 1] > fl + 8.0f && h[0] > fl + 20.0f)
                {
                    c.cand[(size_t) c.candPos] = (float) (60.0 * 10.0 * hopSec / drop);
                    c.candPos = (c.candPos + 1) % t60Cands;
                    c.numCand = jmin (t60Cands, c.numCand + 1);
                    if (c.numCand >= 6)
                    {
                        float tmp[t60Cands];
                        std::copy (c.cand.begin(), c.cand.begin() + c.numCand, tmp);
                        std::nth_element (tmp, tmp + c.numCand / 2, tmp + c.numCand);
                        c.t60 = jlimit (0.08f, 2.0f, tmp[c.numCand / 2]);
                    }
                    std::fill (h.begin(), h.end(), -200.0f);   // la stessa discesa non si conta piu' volte
                }
            }
            if (&c == &ch[0]) t60 = c.t60;
        }

        // ---------------------------------------------------------------- bassi attenuati riportati su
        // Se sotto il taglio la voce vera c'e' ancora (filtri morbidi di microfoni e linee), si alza lei stessa fino al
        // profilo: e' l'originale, non una ricostruzione. Mai oltre il fondo di rumore, mai sotto la fondamentale.
        void lowRestoreUpdate (Chan& c)
        {
            float lv[lrA], tg[lrA];
            for (int a = 0; a < lrA; ++a)
            {
                lv[a] = 10.0f * std::log10 (c.anLt[(size_t) a] + 1.0e-20f);
                tg[a] = templateDensityDb (bandHz[a]) + 10.0f * std::log10 (bandHz[a]);   // passa-banda a Q costante: potenza ~ densita' x f
            }
            float rs[5]; int nrs = 0;
            for (int a = 9; a < lrA; ++a) rs[nrs++] = lv[a] - tg[a];
            std::sort (rs, rs + nrs);
            const float ref = rs[nrs / 2];
            if (c.f0Lt <= 0.0f) { c.lrT.fill (0.0f); return; }   // voce non ancora capita
            const float fMin = lrMinF * c.f0Lt;
            float want[lrN]; float maxDef = 0.0f;
            for (int b = 0; b < lrN; ++b)
            {
                want[b] = 0.0f;
                if (bandHz[b] < fMin) continue;
                const float deficit = ref + tg[b] - lv[b];
                if (bandHz[b] >= lrTrig * c.f0Lt) maxDef = jmax (maxDef, deficit);   // scatta solo se manca voce sopra la fondamentale
                const float nfl = jmin (c.anNfC[(size_t) b], c.anNfP[(size_t) b]);
                const float snr = 10.0f * std::log10 ((c.anLt[(size_t) b] + 1.0e-20f) / (nfl + 1.0e-20f));
                // il rapporto segnale/rumore resta quello che e' (si alza tutto insieme): basta che la voce sia ben sopra il fondo
                want[b] = jlimit (0.0f, rgMax, deficit - 2.0f) * jlimit (0.0f, 1.0f, (snr - rgMargin) / 6.0f);
            }
            if (maxDef > lrOn) c.lowsMissing = true;
            else if (maxDef < lrOn * 0.5f) c.lowsMissing = false;
            if (! c.lowsMissing) std::fill (want, want + lrN, 0.0f);
            // guadagni dei filtri a campana: si correggono le sovrapposizioni tra bande vicine
            float g[lrN]; std::copy (want, want + lrN, g);
            Biquad t;
            for (int it = 0; it < 6; ++it)
            {
                float resp[lrN] {};
                for (int j = 0; j < lrN; ++j)
                {
                    if (g[j] == 0.0f) continue;
                    t.setPeak (sampleRate, bandHz[j], lrQ, g[j]);
                    for (int b = 0; b < lrN; ++b) resp[b] += (float) t.magDb (sampleRate, bandHz[b]);
                }
                for (int b = 0; b < lrN; ++b) g[b] = jlimit (0.0f, rgMax + 6.0f, g[b] + 0.7f * (want[b] - resp[b]));
            }
            for (int b = 0; b < lrN; ++b) c.lrT[(size_t) b] = g[b];
        }

        // ---------------------------------------------------------------- quali frequenze mancano
        void detectGaps (Chan& c)
        {
            auto* dev = c.pref.data();
            for (int k = 0; k < bins; ++k) dev[k] = 10.0f * std::log10 (c.lt[(size_t) k] + 1.0e-20f) - tk[(size_t) k];
            // i bassi recuperati nel tempo non contano: il taglio si misura com'era (la ricostruzione aggiunge solo quel che manca)
            for (int k = 1; k < 32 && k < bins; ++k)
            {
                float g = 0.0f;
                if (binHz[(size_t) k] < 600.0f)
                    for (int b = 0; b < lrN; ++b)
                        if (c.lrC[(size_t) b] != 0.0f) g += (float) c.lrEq[(size_t) b].magDb (sampleRate, binHz[(size_t) k]);
                dev[k] -= g;
            }
            const int r0 = binOf (500.0), r1 = binOf (3000.0);
            auto* sc = c.scratch.data();
            int cnt = 0; for (int k = r0; k <= r1; ++k) sc[cnt++] = dev[k];
            std::nth_element (sc, sc + cnt / 2, sc + cnt);
            const float ref = sc[cnt / 2];
            const int kMin = binOf (60.0), kTop = jmin (bins - 2, binOf (jmin (20000.0, 0.47 * sampleRate)));
            // sotto 1 kHz conta solo la voce: se il livello del parlato e' a ridosso del fondo (ronzii, ventole) e' rumore
            // (solo se il fondo e' forte: entro 40 dB dal parlato dei medi, nell'originale prima del denoiser)
            const int kNoise = binOf (1000.0);
            float refD = 0.0f;
            {
                const int q0 = binOf (300.0), q1 = jmin (kNoise, (int) c.ltD.size() - 1);
                int n = 0; for (int j = q0; j <= q1; ++j) sc[n++] = c.ltD[(size_t) j];
                std::nth_element (sc, sc + n / 2, sc + n);
                refD = sc[n / 2];
            }
            auto voiceBin = [&] (int j)
            {
                if (dev[j] - ref <= -22.0f) return false;
                if (j >= kNoise) return true;
                const float nfl = jmin (c.nfDC[(size_t) j], c.nfDP[(size_t) j]);
                return nfl < refD * 1.0e-4f || c.ltD[(size_t) j] > 6.3f * nfl;   // almeno 8 dB sopra il fondo
            };
            auto present = [&] (int k)
            {
                int p = 0, t = 0;
                for (int j = jmax (1, k - 2); j <= jmin (bins - 1, k + 2); ++j, ++t) p += voiceBin (j) ? 1 : 0;
                return p * 2 > t;
            };
            // bassi: primo bin presente dal basso
            int fl = kMin;
            while (fl < kTop && ! present (fl)) ++fl;
            // bordo "sano": si sale finche' il livello torna normale (entro 6 dB dal profilo), al massimo un'ottava
            auto healthy = [&] (int k) { return dev[k] - ref > -6.0f; };
            { int e = fl; while (e < jmin (kTop, fl * 2) && ! healthy (e)) ++e; if (healthy (e)) fl = e; }
            const double flHz = binHz[(size_t) fl];
            const int newLow = flHz > 140.0 && flHz < 900.0 ? fl : 0;
            if (std::abs (newLow - c.lowBin) > 1) setLowGen (c, newLow);
            // buchi sopra 700 Hz (anche quello in cima)
            Gap found[maxGaps]; int ng = 0;
            const int startK = jmax (fl, binOf (700.0));
            for (int k = startK; k <= kTop && ng < maxGaps; )
            {
                if (present (k)) { ++k; continue; }
                int e = k; while (e + 1 <= kTop && ! present (e + 1)) ++e;
                const bool top = e >= kTop - 1;
                if (e - k + 1 >= 3 || top)
                {
                    // dal bordo sano sotto (e sopra) per sostituire anche la pendenza del filtro
                    int a = k; while (a > jmax (startK, k / 2) && ! healthy (a - 1)) --a;
                    int z = top ? kTop : e; if (! top) while (z < jmin (kTop, e * 2) && ! healthy (z + 1)) ++z;
                    found[ng].a = a; found[ng].b = z; found[ng].top = top;
                    ++ng;
                }
                k = e + 1;
            }
            lowRestoreUpdate (c);
            // il buco in cima per primo (lo usa il riempimento dei buchi stretti)
            std::stable_sort (found, found + ng, [] (const Gap& x, const Gap& y) { return x.top && ! y.top; });
            c.numGaps = ng;
            for (int i = 0; i < ng; ++i) c.gaps[(size_t) i] = found[i];
            if (&c == &ch[0])
            {
                lowCut = c.lowBin > 0 ? binHz[(size_t) c.lowBin] : 0.0f;
                gapStart = ng > 0 && found[0].top ? binHz[(size_t) found[0].a] : 0.0f;
                midGaps = ng - (ng > 0 && found[0].top ? 1 : 0);
            }
        }

        void updateEq (Chan& c)
        {
            float lv[numBands];
            for (int b = 0; b < numBands; ++b) lv[b] = 10.0f * std::log10 (c.lto[(size_t) b] + 1.0e-20f);
            float tg[numBands];
            for (int b = 0; b < numBands; ++b) tg[b] = templateDensityDb (bandHz[b]) + flavourDb[b];
            double r = 0; int nr0 = 0;
            for (int b = 0; b < numBands; ++b) if (bandHz[b] >= 500 && bandHz[b] <= 2000) { r += lv[b] - tg[b]; ++nr0; }
            r /= jmax (1, nr0);
            float cc[numBands];
            for (int b = 0; b < numBands; ++b)
            {
                float v = (float) (tg[b] + r) - lv[b];
                if (! bandValid[b] || lv[b] < tg[b] + r - 40.0f) v = 0.0f;   // banda assente: niente da equalizzare
                cc[b] = jlimit (-8.0f, bandHz[b] <= 160.0f ? 3.0f : 6.0f, v);
            }
            for (int b = 0; b < numBands; ++b)
            {
                const float l = cc[jmax (0, b - 1)], m = cc[b], h = cc[jmin (numBands - 1, b + 1)];
                c.eqT[(size_t) b] = 0.25f * l + 0.5f * m + 0.25f * h;
            }
        }

        std::unique_ptr<NoiseReduction> nr;
        std::unique_ptr<dsp::FFT> fft;
        AudioBuffer<float> wetBuf;
        std::array<Chan, 2> ch;
        std::vector<float> win, binHz, tk, eqFr, mixW;
        std::vector<int> eqLo;
        int bandA[numBands] {}, bandZ[numBands] {};
        bool bandValid[numBands] {};
        double sampleRate = 48000.0, hopSec = 0.005, selW = 1.0;
        int order = 10, N = 1024, H = 256, bins = 513, Lc = 64, nrLat = 0, dryMask = 0, pitchDec = 4, pitchTauMin = 28, pitchTauMax = 207, pitchLen = 574, tdFrames = 8, lastAlgo = -1;
        bool wasLinked = true;
        GainRamp inRamp[2], outRamp[2];
        float lastMix[6] { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
        /** La latenza si dichiara sul thread dei messaggi: il thread audio scrive solo il valore e chiede l'aggiornamento. */
        struct LatencyPoster : AsyncUpdater
        {
            explicit LatencyPoster (AudioProcessor& p) : owner (p) {}
            ~LatencyPoster() override { cancelPendingUpdate(); }
            void post (int v) { value.store (v, std::memory_order_relaxed); triggerAsyncUpdate(); }
            void handleAsyncUpdate() override { owner.setLatencySamples (value.load (std::memory_order_relaxed)); }
            AudioProcessor& owner;
            std::atomic<int> value { 0 };
        } latencyPoster { *this };
        float peakDecay = 0.99999f, ltAlpha = 0.0015f, rvTh = 0.6f, rvW = 0.3f, rvForce = 0.0f;
        int dbgOff = 0;
        float holeTh = 0.01f, holeFill = 0.1f;
        static constexpr double lrQ = 3.0;
        static constexpr double kMinF = 0.8;   // sotto 0,8 x la fondamentale la voce non ha armoniche: niente da generare
        static constexpr float lrMinF = 0.4f;
        static constexpr float lrOn = 6.0f;    // dB mancanti sopra la fondamentale perche' il recupero si attivi
        static constexpr float lrTrig = 0.9f;  // il recupero dei residui scende di piu' (li' la voce vera c'e', anche se debole)
        static constexpr float rgMax = 40.0f;     // dB massimi di recupero dei bassi attenuati
        static constexpr float rgMargin = 12.0f;  // dB minimi della voce sopra il fondo di rumore per recuperarla

        double emaxDecay = 0.999;
    };
}
