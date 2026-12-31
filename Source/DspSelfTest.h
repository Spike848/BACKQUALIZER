#pragma once

#include "AudioEngine.h"
#include "GlitchSelfTest.h"

/** Autotest DSP senza dispositivi reali: deriva del cavo virtuale, click dell'EQ, CPU.
    Uso: BACKQUALIZER.exe --test-dsp "log.txt" */
double bqProcessMemoryMB();   // WinUtil.cpp

namespace DspSelfTest
{
    using namespace juce;

    template <typename A>
    void configureAux (A& a, double sr, int mainBlock, int devBlock)
    {
        if constexpr (requires { a.configure (sr, mainBlock, devBlock); })
            a.configure (sr, mainBlock, devBlock);
    }

    /** Simula due orologi indipendenti per "seconds" secondi. outputDir = true: il motore scrive nel cavo. */
    inline String driftTest (double ppm, bool outputDir, double seconds = 1200.0, double stallAt = -1.0)
    {
        AuxDevice aux ("sim", ! outputDir);
        const double mainRate = 48000.0, devRate = 48000.0 * (1.0 + ppm * 1.0e-6);
        const int mainBlock = 256, devBlock = 480;
        const double pRate = outputDir ? mainRate : devRate, cRate = outputDir ? devRate : mainRate;
        const int pBlock = outputDir ? mainBlock : devBlock, cBlock = outputDir ? devBlock : mainBlock;
        constexpr double wrap = 1048576.0;
        configureAux (aux, mainRate, mainBlock, devBlock);

        AudioBuffer<float> pBuf (2, 4096), cBuf (2, 4096);
        Random rnd (42);
        double tp = 0.0, tc = 0.0005, tpNom = 0.0, tcNom = 0.0005;   // jitter attorno a un orologio regolare (non cumulativo)
        int64 produced = 0, consumed = 0;
        float prev1 = 0.0f, prev2 = 0.0f;
        int glitchBlocks = 0, silentBlocks = 0, nLat = 0, nLast = 0;
        double sumLat = 0.0, maxLat = 0.0, sumLast = 0.0;

        while (tc < seconds)
        {
            if (tp <= tc)
            {
                for (int i = 0; i < pBlock; ++i)
                {
                    const auto k = produced + i;
                    pBuf.setSample (0, i, 0.5f * (float) std::sin (MathConstants<double>::twoPi * 440.0 * (double) k / pRate));
                    pBuf.setSample (1, i, (float) (std::fmod ((double) k, wrap) / wrap));
                }
                produced += pBlock;
                if (outputDir)
                {
                    aux.scratch.copyFrom (0, 0, pBuf, 0, 0, pBlock);
                    aux.scratch.copyFrom (1, 0, pBuf, 1, 0, pBlock);
                    aux.pushFromMain (pBlock);
                }
                else
                {
                    aux.audioDeviceIOCallbackWithContext (pBuf.getArrayOfReadPointers(), 2, nullptr, 0, pBlock, {});
                }
                tpNom += pBlock / pRate;
                tp = tpNom + rnd.nextDouble() * 0.0005;   // callback in ritardo fino a 0,5 ms
                continue;
            }

            if (stallAt > 0.0 && tc >= stallAt)   // il consumatore si blocca per 300 ms
            {
                stallAt = -1.0;
                tcNom += 0.3;
                tc = tcNom;
                continue;
            }

            if (outputDir)
                aux.audioDeviceIOCallbackWithContext (nullptr, 0, cBuf.getArrayOfWritePointers(), 2, cBlock, {});
            else
            {
                aux.pullToMain (cBlock);
                cBuf.copyFrom (0, 0, aux.scratch, 0, 0, cBlock);
                cBuf.copyFrom (1, 0, aux.scratch, 1, 0, cBlock);
            }
            consumed += cBlock;
            tcNom += cBlock / cRate;
            tc = tcNom + rnd.nextDouble() * 0.0005;

            if (tc < 2.0)   // avvio: non misurato, ma la storia del rilevatore di click resta valida
            {
                prev2 = cBuf.getSample (0, cBlock - 2); prev1 = cBuf.getSample (0, cBlock - 1);
                continue;
            }

            const float* l = cBuf.getReadPointer (0);
            const float* r = cBuf.getReadPointer (1);
            bool glitch = false, silent = true;
            for (int i = 0; i < cBlock; ++i)
            {
                if (l[i] != 0.0f) silent = false;
                if (std::abs (l[i] - 2.0f * prev1 + prev2) > 0.02f) glitch = true;
                prev2 = prev1; prev1 = l[i];
            }
            if (silent) { ++silentBlocks; continue; }
            if (glitch) ++glitchBlocks;

            // latenza: il canale R porta il numero del campione prodotto (modulo 2^20)
            const double v = (double) r[cBlock - 1] * wrap;
            const double src = v + std::round (((double) produced - v) / wrap) * wrap;
            const double latMs = ((double) produced - src) / pRate * 1000.0;
            if (r[cBlock - 1] == 0.0f || latMs < 0.0 || latMs > 1000.0) continue;   // lettura spuria (giro del contatore o blocco incompleto)
            sumLat += latMs; ++nLat; maxLat = jmax (maxLat, latMs);
            if (tc > seconds - 60.0) { sumLast += latMs; ++nLast; }
        }

        return String (outputDir ? "motore -> cavo" : "cavo -> motore") + ", deriva " + String (ppm, 0) + " ppm, "
             + String ((int) (seconds / 60)) + " min: blocchi con click " + String (glitchBlocks)
             + ", blocchi muti " + String (silentBlocks)
             + ", latenza FIFO media " + String (nLat > 0 ? sumLat / nLat : 0.0, 2) + " ms"
             + ", ultimo minuto " + String (nLast > 0 ? sumLast / nLast : 0.0, 2) + " ms"
             + ", massima " + String (maxLat, 2) + " ms\n";
    }

    inline void setParam (AudioProcessor& p, const String& id, float realValue)
    {
        for (auto* q : p.getParameters())
            if (auto* rp = dynamic_cast<RangedAudioParameter*> (q))
                if (rp->getParameterID() == id)
                    rp->setValueNotifyingHost (rp->convertTo0to1 (realValue));
    }

    inline std::unique_ptr<AudioPluginInstance> makeFx (int index, int bs)
    {
        auto p = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[(size_t) index]));
        p->setRateAndBufferSizeDetails (48000.0, bs);
        p->prepareToPlay (48000.0, bs);
        return p;
    }

    /** Accende una seconda banda lontana dal segnale: idealmente l'uscita non cambia. */
    inline String eqClickTest()
    {
        auto eq = makeFx (1, 256);
        setParam (*eq, "b1On", 1.0f); setParam (*eq, "b1Freq", 1000.0f); setParam (*eq, "b1Gain", 6.0f);
        setParam (*eq, "hpOn", 1.0f); setParam (*eq, "hpFreq", 30.0f);
        AudioBuffer<float> b (2, 256); MidiBuffer midi;
        float p1 = 0, p2 = 0, steady = 0, atToggle = 0;
        int64 k = 0;
        for (int block = 0; block < 400; ++block)
        {
            if (block == 300) { setParam (*eq, "b2On", 1.0f); setParam (*eq, "b2Freq", 8000.0f); setParam (*eq, "b2Gain", 3.0f); }
            for (int i = 0; i < 256; ++i, ++k)
                for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.5f * (float) std::sin (MathConstants<double>::twoPi * 200.0 * (double) k / 48000.0));
            eq->processBlock (b, midi);
            for (int i = 0; i < 256; ++i)
            {
                const float x = b.getSample (0, i), d = std::abs (x - 2.0f * p1 + p2);
                p2 = p1; p1 = x;
                if (block >= 100 && block < 300) steady = jmax (steady, d);
                if (block >= 300 && block < 302) atToggle = jmax (atToggle, d);
            }
        }
        return "EQ parametrico, accensione di una banda a 8 kHz con sinusoide a 200 Hz: salto massimo "
             + String (atToggle, 5) + " (a regime " + String (steady, 5) + ", rapporto " + String (atToggle / jmax (1.0e-9f, steady), 1) + "x)\n";
    }

    /** Limitatore su una traccia: suona, viene mutata, poi riaccesa con ingresso muto.
        Dopo la riaccensione non deve uscire l'audio rimasto nel look-ahead. */
    inline String muteTailTest()
    {
        AudioPluginFormatManager fm;
        AudioEngine engine (fm);
        engine.prepareForTest (48000.0, 256, 2, 2);
        auto* t = engine.addTrack ("T", Colours::white);
        t->inRoute = { "", 0, true };
        engine.applyRouting (*t, nullptr, nullptr, true, false);
        String err;
        auto* slot = engine.addPlugin (*t, AuditionFx::describe (AuditionFx::infos()[3]), err);
        if (slot == nullptr) return "Coda dopo il mute: plugin non caricato\n";
        setParam (*slot->instance, "lookahead", 20.0f);

        AudioBuffer<float> in (2, 256), out (2, 256);
        int64 k = 0;
        auto run = [&] (int blocks, bool sine) -> float
        {
            float peak = 0.0f;
            for (int bl = 0; bl < blocks; ++bl)
            {
                for (int i = 0; i < 256; ++i, ++k)
                    for (int c = 0; c < 2; ++c) in.setSample (c, i, sine ? 0.5f * (float) std::sin ((double) k * 0.05) : 0.0f);
                engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
                peak = jmax (peak, out.getMagnitude (0, 256));
            }
            return peak;
        };
        run (100, true);
        t->mute = true;
        run (200, true);
        t->mute = false;
        const float after = run (10, false);
        return "Coda dopo il mute (limitatore, look-ahead 20 ms): picco riascoltato " + String (after, 5) + " (ideale 0)\n";
    }

    /** Cambio di catena (preset) con una sinusoide: salto massimo con e senza dissolvenza incrociata. */
    inline String crossfadeTest()
    {
        String log;
        for (bool fade : { false, true })
        {
            AudioPluginFormatManager fm;
            AudioEngine engine (fm);
            engine.prepareForTest (48000.0, 256, 2, 2);
            auto* t = engine.addTrack ("T", Colours::white);
            t->inRoute = { "", 0, true };
            engine.applyRouting (*t, nullptr, nullptr, true, false);
            String err;
            auto* a = engine.addPlugin (*t, AuditionFx::describe (AuditionFx::infos()[1]), err);
            setParam (*a->instance, "b1On", 1.0f); setParam (*a->instance, "b1Freq", 200.0f); setParam (*a->instance, "b1Gain", 12.0f);
            Track tmp;
            auto* b = engine.addPlugin (tmp, AuditionFx::describe (AuditionFx::infos()[1]), err);
            setParam (*b->instance, "b1On", 1.0f); setParam (*b->instance, "b1Freq", 200.0f); setParam (*b->instance, "b1Gain", -12.0f);

            AudioBuffer<float> in (2, 256), out (2, 256);
            int64 k = 0;
            float p1 = 0, p2 = 0, steady = 0, atSwitch = 0;
            for (int block = 0; block < 400; ++block)
            {
                if (block == 300) engine.replacePlugins (*t, std::move (tmp.plugins), fade);
                for (int i = 0; i < 256; ++i, ++k)
                    for (int c = 0; c < 2; ++c) in.setSample (c, i, 0.2f * (float) std::sin (MathConstants<double>::twoPi * 200.0 * (double) k / 48000.0));
                engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
                for (int i = 0; i < 256; ++i)
                {
                    const float x = out.getSample (0, i), d = std::abs (x - 2.0f * p1 + p2);
                    p2 = p1; p1 = x;
                    if (block >= 100 && block < 300) steady = jmax (steady, d);
                    if (block >= 300 && block < 320) atSwitch = jmax (atSwitch, d);
                }
            }
            engine.collectFinishedFades();
            log << "Cambio preset (EQ +12 -> -12 dB a 200 Hz) " << (fade ? "con dissolvenza" : "senza dissolvenza")
                << ": salto " << String (atSwitch / jmax (1.0e-9f, steady), 1) << "x il normale"
                << (fade ? ", catena vecchia liberata: " + String (t->fadingPlugins.empty() ? "si'" : "NO") : String()) << "\n";
        }
        return log;
    }

    /** Un "plugin" che va in crash (scrive a un indirizzo non valido): il motore deve escluderlo e continuare. */
    inline String crashGuardTest()
    {
        struct CrashFx : AuditionFx::EffectBase
        {
            CrashFx() : EffectBase (AuditionFx::infos()[2]) {}
            void prepareToPlay (double, int) override {}
            void processFx (AudioBuffer<float>&, MidiBuffer&) override
            {
                if (++calls == 3) { volatile int* bad = nullptr; *bad = 1; }
            }
            bool readAudition (const XmlElement&) override { return false; }
            void writeAudition (XmlElement&) override {}
            AudioProcessorEditor* createEditor() override { return nullptr; }
            int calls = 0;
        };
        AudioPluginFormatManager fm;
        AudioEngine engine (fm);
        engine.prepareForTest (48000.0, 256, 2, 2);
        auto* t = engine.addTrack ("T", Colours::white);
        t->inRoute = { "", 0, true };
        engine.applyRouting (*t, nullptr, nullptr, true, false);
        auto slot = std::make_unique<PluginSlot>();
        slot->instance = std::make_unique<CrashFx>();
        auto* s = engine.insertPlugin (*t, std::move (slot), 0);
        AudioBuffer<float> in (2, 256), out (2, 256);
        float peakAfter = 0.0f;
        for (int block = 0; block < 20; ++block)
        {
            for (int i = 0; i < 256; ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i, 0.25f * (float) std::sin (i * 0.1));
            engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
            if (block > 5) peakAfter = jmax (peakAfter, out.getMagnitude (0, 256));
        }
        return "Plugin in crash: " + String (s->crashed.load() ? "fermato ed escluso" : "NON rilevato")
             + ", l'audio continua (picco dopo il crash " + String (peakAfter, 3) + ")\n";
    }

    /** Controlli di base degli effetti integrati nuovi. */
    inline String builtinTests()
    {
        String log;
        auto sine = [] (AudioBuffer<float>& b, int64& k, double fL, double fR, float amp)
        {
            for (int i = 0; i < b.getNumSamples(); ++i, ++k)
            {
                b.setSample (0, i, amp * (float) std::sin (MathConstants<double>::twoPi * fL * (double) k / 48000.0));
                b.setSample (1, i, amp * (float) std::sin (MathConstants<double>::twoPi * fR * (double) k / 48000.0 + 1.0));
            }
        };
        MidiBuffer midi;
        {   // allargamento: 0% = mono perfetto
            auto w = makeFx (5, 256);
            setParam (*w, "width", 0.0f);
            AudioBuffer<float> b (2, 256); int64 k = 0; float diff = 0;
            for (int bl = 0; bl < 50; ++bl) { sine (b, k, 300, 500, 0.3f); w->processBlock (b, midi); for (int i = 0; i < 256; ++i) diff = jmax (diff, std::abs (b.getSample (0, i) - b.getSample (1, i))); }
            log << "Allargamento a 0%: differenza L-R " << String (diff, 6) << " (ideale 0)\n";
        }
        {   // multibanda neutro: le bande ricomposte devono dare lo stesso volume (filtro passa-tutto)
            auto m = makeFx (6, 256);
            for (int b = 0; b < 3; ++b) setParam (*m, "ratio" + String (b), 1.0f);
            for (double f : { 100.0, 1000.0, 8000.0 })
            {
                AudioBuffer<float> b (2, 256); int64 k = 0; double eIn = 0, eOut = 0;
                for (int bl = 0; bl < 200; ++bl)
                {
                    sine (b, k, f, f, 0.3f);
                    if (bl >= 100) eIn += b.getRMSLevel (0, 0, 256);
                    m->processBlock (b, midi);
                    if (bl >= 100) eOut += b.getRMSLevel (0, 0, 256);
                }
                log << "Multibanda neutro a " << String ((int) f) << " Hz: " << String (Decibels::gainToDecibels (eOut / eIn), 2) << " dB (ideale 0)\n";
            }
            // compressione reale: -12 dB di soglia su un segnale forte
            for (int b = 0; b < 3; ++b) { setParam (*m, "ratio" + String (b), 4.0f); setParam (*m, "thr" + String (b), -30.0f); }
            AudioBuffer<float> b (2, 256); int64 k = 0;
            for (int bl = 0; bl < 200; ++bl) { sine (b, k, 1000, 1000, 0.5f); m->processBlock (b, midi); }
            // look-ahead: un colpo improvviso a 1 kHz. Senza look-ahead il primo picco passa, con 5 ms viene preso
            for (float la : { 0.0f, 5.0f })
            {
                auto m2 = makeFx (6, 256);
                for (int bb = 0; bb < 3; ++bb) { setParam (*m2, "ratio" + String (bb), 20.0f); setParam (*m2, "thr" + String (bb), -30.0f); setParam (*m2, "att" + String (bb), 1.0f); }
                setParam (*m2, "lookahead", la);
                AudioBuffer<float> bb2 (2, 256); int64 kk = 0; float firstPeak = 0;
                for (int bl = 0; bl < 40; ++bl)
                {
                    sine (bb2, kk, 1000, 1000, bl >= 20 ? 0.8f : 0.0f);
                    m2->processBlock (bb2, midi);
                    if (bl >= 20 && bl < 23) firstPeak = jmax (firstPeak, bb2.getMagnitude (0, 0, 256));
                }
                log << "Multibanda 20:1, colpo improvviso a -2 dBFS, look-ahead " << String (la, 0) << " ms: picco in uscita "
                    << String (Decibels::gainToDecibels (firstPeak), 1) << " dBFS, latenza " << m2->getLatencySamples() << " campioni\n";
            }
            log << "Multibanda 4:1 a -30 dB, 1 kHz forte: riduzione banda media " << String (dynamic_cast<AuditionFx::EffectBase&> (*m).meterB.load(), 1) << " dB\n";
        }
        {   // de-esser: vocale finta (armoniche a 150 Hz, -6 dB/ottava) e "s" finta (rumore 5-10 kHz), a volumi diversi
            auto vowel = [] (int64 k) { double s = 0; for (int h = 1; h <= 30; ++h) s += std::sin (MathConstants<double>::twoPi * 150.0 * h * k / 48000.0 + h) / h; return (float) (s * 0.35); };
            AudioBuffer<float> sib (1, 48000);
            {
                Random rnd (11);
                AuditionFx::StereoBiquad hp1, hp2, lp1, lp2;
                hp1.c = AuditionFx::Biquad::pass2 (48000.0, 5000.0, 0.54, true); hp2.c = AuditionFx::Biquad::pass2 (48000.0, 5000.0, 1.31, true);
                lp1.c = AuditionFx::Biquad::pass2 (48000.0, 10000.0, 0.54, false); lp2.c = AuditionFx::Biquad::pass2 (48000.0, 10000.0, 1.31, false);
                for (int i = 0; i < 48000; ++i) sib.setSample (0, i, lp2.process (lp1.process (hp2.process (hp1.process (rnd.nextFloat() * 2.0f - 1.0f, 0), 0), 0), 0));
                sib.applyGain (1.0f / jmax (1.0e-6f, sib.getMagnitude (0, 0, 48000)));
            }
            for (int det = 0; det < 2; ++det)
                for (int what = 0; what < 2; ++what)
                    for (float levelDb : { -36.0f, -12.0f })
                    {
                        auto d = makeFx (7, 256);
                        setParam (*d, "detect", (float) det);
                        setParam (*d, "threshold", -30.0f);
                        const float amp = Decibels::decibelsToGain (levelDb);
                        AudioBuffer<float> b (2, 256); double eIn = 0, eOut = 0; int64 k = 0;
                        for (int bl = 0; bl < 150; ++bl)
                        {
                            for (int i = 0; i < 256; ++i, ++k)
                            {
                                const float x = amp * (what == 0 ? vowel (k) : sib.getSample (0, (int) (k % 48000)));
                                b.setSample (0, i, x); b.setSample (1, i, x);
                            }
                            if (bl >= 50) eIn += b.getRMSLevel (0, 0, 256);
                            d->processBlock (b, midi);
                            if (bl >= 50) eOut += b.getRMSLevel (0, 0, 256);
                        }
                        log << "De-esser " << (det == 0 ? "intelligente" : "classico") << ", " << (what == 0 ? "vocale" : "\"s\"") << " a "
                            << String ((int) levelDb) << " dBFS: " << String (Decibels::gainToDecibels (eOut / eIn), 2) << " dB\n";
                    }
            // trasparenza: senza sibilanti l'uscita deve essere l'ingresso ritardato, identico
            {
                auto d = makeFx (7, 256);
                AudioBuffer<float> b (2, 256); std::vector<float> in, out; int64 k = 0;
                for (int bl = 0; bl < 100; ++bl)
                {
                    for (int i = 0; i < 256; ++i, ++k) { const float x = 0.3f * vowel (k); b.setSample (0, i, x); b.setSample (1, i, x); in.push_back (x); }
                    d->processBlock (b, midi);
                    for (int i = 0; i < 256; ++i) out.push_back (b.getSample (0, i));
                }
                const int lat = d->getLatencySamples();
                float diff = 0;
                for (size_t i = 10000; i < out.size(); ++i) diff = jmax (diff, std::abs (out[i] - in[i - (size_t) lat]));
                log << "De-esser senza sibilanti: differenza dall'ingresso " << String (Decibels::gainToDecibels (diff, -200.0f), 1)
                    << " dBFS (latenza " << lat << " campioni = " << String (lat / 48.0, 2) << " ms)\n";
            }
        }
        {   // qualita' della riduzione rumore: musica (accordo tenuto) + fruscio. Quanto rumore se ne va e quanto
            // segnale resta (misurati separatamente processando lo stesso rumore e lo stesso segnale: il guadagno e' quasi lineare)
            for (int mode = 0; mode < 4; ++mode)
            {
                auto run = [&] (bool withMusic, bool withNoise, float gatePct, bool post) -> double
                {
                    auto nr = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[8]));
                    setParam (*nr, "engine", (float) mode);
                    setParam (*nr, "intensity", 3.0f);
                    setParam (*nr, "gate", gatePct);
                    setParam (*nr, "postFilter", post ? 1.0f : 0.0f);
                    nr->setRateAndBufferSizeDetails (48000.0, 256);
                    nr->prepareToPlay (48000.0, 256);
                    dynamic_cast<AuditionFx::NoiseReduction*> (nr.get())->freezeWhenSilent = false;
                    AudioBuffer<float> b (2, 256); Random rnd (21); int64 k = 0; double e = 0;
                    const int blocks = 48000 * 6 / 256;
                    for (int bl = 0; bl < blocks; ++bl)
                    {
                        for (int i = 0; i < 256; ++i, ++k)
                        {
                            float x = 0.0f;
                            if (withMusic) for (double f : { 220.0, 277.2, 329.6, 440.0, 880.0 }) x += 0.05f * (float) std::sin (MathConstants<double>::twoPi * f * k / 48000.0);
                            if (withNoise) x += (rnd.nextFloat() - 0.5f) * 0.02f;
                            b.setSample (0, i, x); b.setSample (1, i, x);
                        }
                        nr->processBlock (b, midi);
                        if (bl > blocks / 2) e += b.getRMSLevel (0, 0, 256);
                    }
                    return e;
                };
                const double music = run (true, false, 0.0f, false), noise = run (false, true, 0.0f, false), both = run (true, true, 0.0f, false);
                // riferimento: livelli senza elaborazione (stessa formula)
                log << "Riduzione rumore " << (mode == 0 ? "DeepFilterNet" : mode == 1 ? "RNNoise" : mode == 2 ? "Spettrale" : "Voce rapida")
                    << ", accordo tenuto + fruscio (intensita' molto forte): rumore da solo " << String (Decibels::gainToDecibels (noise / (0.02 / std::sqrt (12.0) * (48000 * 6 / 256 - 48000 * 6 / 256 / 2 - 1))), 1)
                    << " dB, accordo da solo " << String (Decibels::gainToDecibels (music / (0.05 * std::sqrt (5.0 / 2.0) * (48000 * 6 / 256 - 48000 * 6 / 256 / 2 - 1))), 1)
                    << " dB, accordo + fruscio " << String (Decibels::gainToDecibels (both / (std::sqrt (0.0025 * 2.5 + 0.0004 / 12.0) * (48000 * 6 / 256 - 48000 * 6 / 256 / 2 - 1))), 1) << " dB\n";
                if (mode == 0)
                    log << "  DeepFilterNet con pulizia extra, rumore da solo " << String (Decibels::gainToDecibels (run (false, true, 0.0f, true) / (0.02 / std::sqrt (12.0) * (48000 * 6 / 256 - 48000 * 6 / 256 / 2 - 1))), 1) << " dB\n";
                if (mode == 1)
                    log << "  RNNoise con silenzio tra le parole 100%, rumore da solo " << String (Decibels::gainToDecibels (run (false, true, 100.0f, false) / (0.02 / std::sqrt (12.0) * (48000 * 6 / 256 - 48000 * 6 / 256 / 2 - 1))), 1) << " dB\n";
            }
        }
        {   // riduzione rumore: voce finta (sinusoidi a impulsi) + rumore bianco
            for (int mode = 0; mode < 4; ++mode)
                for (double sr : { 48000.0, 44100.0 })
                {
                    auto nr = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[8]));
                    setParam (*nr, "engine", (float) mode);
                    setParam (*nr, "intensity", 4.0f);
                    nr->setRateAndBufferSizeDetails (sr, 256);
                    nr->prepareToPlay (sr, 256);
                    auto* fx = dynamic_cast<AuditionFx::NoiseReduction*> (nr.get());
                    AudioBuffer<float> b (2, 256); Random rnd (3); double eIn = 0, eOut = 0, secs = 0;
                    const int blocks = (int) (sr * 6 / 256);
                    for (int bl = 0; bl < blocks; ++bl)
                    {
                        for (int c = 0; c < 2; ++c) for (int i = 0; i < 256; ++i) b.setSample (c, i, (rnd.nextFloat() - 0.5f) * 0.05f);
                        if (bl > blocks / 3) eIn += b.getRMSLevel (0, 0, 256);
                        const auto t0 = Time::getHighResolutionTicks();
                        nr->processBlock (b, midi);
                        secs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                        if (bl > blocks / 3) eOut += b.getRMSLevel (0, 0, 256);
                    }
                    log << "Riduzione rumore " << (mode == 0 ? "DeepFilterNet" : mode == 1 ? "RNNoise" : mode == 2 ? "Spettrale" : "Voce rapida") << " a " << String ((int) sr) << " Hz, solo rumore bianco: "
                        << String (Decibels::gainToDecibels (eOut / jmax (1.0e-12, eIn)), 1) << " dB, latenza "
                        << String (nr->getLatencySamples() * 1000.0 / sr, 1) << " ms, CPU stereo " << String (secs / 6.0 * 100.0, 2) << " %"
                        << (fx != nullptr && ! fx->isAvailable() ? "  (motori non inclusi)" : "") << "\n";
                }
        }
        {   // intensita' "Media" (limite 12 dB) e verifica della latenza dichiarata con un segnale simile alla voce
            for (int mode = 0; mode < 4; ++mode)
                for (double sr : { 48000.0, 44100.0 })
                {
                    auto nr = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[8]));
                    setParam (*nr, "engine", (float) mode);
                    setParam (*nr, "intensity", 1.0f);
                    nr->setRateAndBufferSizeDetails (sr, 256);
                    nr->prepareToPlay (sr, 256);
                    AudioBuffer<float> b (2, 256);
                    Random rnd (5);
                    const int blocks = (int) (sr * 6 / 256);
                    std::vector<float> in, out, outR;
                    double eIn = 0, eOut = 0, ph = 0;
                    for (int bl = 0; bl < blocks; ++bl)
                    {
                        const bool voice = bl >= blocks / 2;   // prima meta': solo rumore; poi "vocale" con glissando
                        for (int i = 0; i < 256; ++i)
                        {
                            const double t = (double) (bl * 256 + i) / sr;
                            float x = (rnd.nextFloat() - 0.5f) * 0.02f;
                            if (voice)
                            {
                                ph += MathConstants<double>::twoPi * (140.0 + 60.0 * std::sin (t * 2.7)) / sr;
                                for (int h = 1; h <= 12; ++h) x += (float) (0.08 / h * std::sin (ph * h));
                            }
                            b.setSample (0, i, x); b.setSample (1, i, x);
                        }
                        const bool noiseWindow = bl > blocks / 6 && bl < blocks / 2 - 10;
                        if (noiseWindow) eIn += b.getRMSLevel (0, 0, 256);
                        if (voice) for (int i = 0; i < 256; ++i) in.push_back (b.getSample (0, i));
                        nr->processBlock (b, midi);
                        if (noiseWindow) eOut += b.getRMSLevel (0, 0, 256);
                        if (voice) for (int i = 0; i < 256; ++i) { out.push_back (b.getSample (0, i)); outR.push_back (b.getSample (1, i)); }
                    }
                    // allineamento L/R: stesso segnale sui due canali, il ritardo di R deve essere lo stesso di L
                    int bestLag = 0; double best = -1.0;
                    for (int lag = 0; lag < (int) (sr * 0.08); ++lag)
                    {
                        double s = 0;
                        for (size_t i = (size_t) (sr * 0.5); i + (size_t) lag < out.size() && i < (size_t) (sr * 2.0); ++i) s += in[i] * out[i + (size_t) lag];
                        if (s > best) { best = s; bestLag = lag; }
                    }
                    int bestLagR = 0; best = -1.0;
                    for (int lag = 0; lag < (int) (sr * 0.08); ++lag)
                    {
                        double s = 0;
                        for (size_t i = (size_t) (sr * 0.5); i + (size_t) lag < outR.size() && i < (size_t) (sr * 2.0); ++i) s += in[i] * outR[i + (size_t) lag];
                        if (s > best) { best = s; bestLagR = lag; }
                    }
                    log << "Riduzione rumore " << (mode == 0 ? "DeepFilterNet" : mode == 1 ? "RNNoise" : mode == 2 ? "Spettrale" : "Voce rapida") << " a " << String ((int) sr) << " Hz, intensita' media: rumore "
                        << String (Decibels::gainToDecibels (eOut / jmax (1.0e-12, eIn)), 1) << " dB; ritardo misurato "
                        << bestLag << " (R " << bestLagR << ") campioni, dichiarato " << nr->getLatencySamples() << "\n";
                }
        }
        return log;
    }

    /** Mono automatico: L = R per 3 s, poi diversi per 3 s, poi di nuovo uguali. Confronto con l'elaborazione stereo sempre attiva. */
    inline String autoMonoTest()
    {
        String log;
        MidiBuffer midi;
        for (int mode : { 0, 2 })
        {
            std::vector<float> outR[2];
            double linkedSecs[2] {};
            bool linkedSeen = false;
            for (int f = 0; f < 2; ++f)
            {
                auto fx = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[8]));
                setParam (*fx, "engine", (float) mode);
                fx->setRateAndBufferSizeDetails (48000.0, 256);
                fx->prepareToPlay (48000.0, 256);
                auto* nr = dynamic_cast<AuditionFx::NoiseReduction*> (fx.get());
                nr->autoMono = f == 0;
                Random rnd (8), rnd2 (9);
                AudioBuffer<float> b (2, 256);
                int64 k = 0;
                for (int bl = 0; bl < 48000 * 9 / 256; ++bl)
                {
                    const bool differ = bl >= 562 && bl < 1125;
                    for (int i = 0; i < 256; ++i, ++k)
                    {
                        const float x = (rnd.nextFloat() - 0.5f) * 0.03f + 0.2f * (float) std::sin (k * 0.031);
                        const float y = differ ? (rnd2.nextFloat() - 0.5f) * 0.03f + 0.2f * (float) std::sin (k * 0.047) : x;
                        b.setSample (0, i, x); b.setSample (1, i, y);
                    }
                    const auto t0 = Time::getHighResolutionTicks();
                    fx->processBlock (b, midi);
                    if (bl >= 300 && bl < 550) linkedSecs[f] += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                    if (f == 0 && bl == 500 && nr->isAutoLinked()) linkedSeen = true;
                    for (int i = 0; i < 256; ++i) outR[f].push_back (b.getSample (1, i));
                }
            }
            // salti a destra nei passaggi (picco della differenza tra campioni vicini), rispetto allo stereo sempre attivo
            auto jump = [] (const std::vector<float>& v, int from, int to)
            {
                float j = 0; for (int i = from + 1; i < to; ++i) j = jmax (j, std::abs (v[(size_t) i] - v[(size_t) i - 1])); return j;
            };
            const int t1 = 562 * 256, t2 = 1125 * 256, w = 48000 / 2;
            log << "Mono automatico " << (mode == 0 ? "DeepFilterNet" : "Spettrale") << ": legato " << (linkedSeen ? "si'" : "NO")
                << ", CPU nel tratto L = R " << String (linkedSecs[1] / (250 * 256 / 48000.0) * 100.0, 2) << "% -> " << String (linkedSecs[0] / (250 * 256 / 48000.0) * 100.0, 2)
                << "%; salto massimo a destra nei passaggi " << String (jmax (jump (outR[0], t1 - 100, t1 + w), jump (outR[0], t2 - 100, t2 + w)), 3)
                << " (stereo sempre: " << String (jmax (jump (outR[1], t1 - 100, t1 + w), jump (outR[1], t2 - 100, t2 + w)), 3) << ")\n";
        }
        return log;
    }

    /** Cambi rapidi: Canali Mono -> Stereo -> Mono in 100 ms e cambio di motore. Nessun salto oltre a quelli del segnale. */
    inline String switchTest()
    {
        String log;
        MidiBuffer midi;
        auto fx = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[8]));
        setParam (*fx, "engine", 2.0f);
        fx->setRateAndBufferSizeDetails (48000.0, 256);
        fx->prepareToPlay (48000.0, 256);
        AudioBuffer<float> b (2, 256); Random rnd (3); int64 k = 0;
        std::vector<float> outR;
        float maxJump = 0;
        for (int bl = 0; bl < 48000 * 4 / 256; ++bl)
        {
            if (bl == 200) setParam (*fx, "channels", 1.0f);
            if (bl == 300) setParam (*fx, "channels", 0.0f);
            if (bl == 318) setParam (*fx, "channels", 1.0f);   // di nuovo mono durante la sfumatura
            if (bl == 400) setParam (*fx, "channels", 0.0f);
            if (bl == 500) setParam (*fx, "engine", 1.0f);
            for (int i = 0; i < 256; ++i, ++k)
            {
                const float x = 0.2f * (float) std::sin (k * 0.01), y = 0.2f * (float) std::sin (k * 0.013);
                b.setSample (0, i, x); b.setSample (1, i, y);
            }
            fx->processBlock (b, midi);
            if (bl == 505) dynamic_cast<AuditionFx::NoiseReduction*> (fx.get())->flushPendingForTest();   // come farebbe il thread dei messaggi
            for (int i = 0; i < 256; ++i) outR.push_back (b.getSample (1, i));
        }
        auto jumpIn = [&] (int fromBl, int toBl)
        {
            float j = 0; for (int i = fromBl * 256 + 1; i < toBl * 256; ++i) j = jmax (j, std::abs (outR[(size_t) i] - outR[(size_t) i - 1])); return j;
        };
        for (size_t i = 48000; i < outR.size(); ++i) maxJump = jmax (maxJump, std::abs (outR[i] - outR[i - 1]));
        log << "Cambi rapidi, salto massimo a destra (il segnale da solo arriva a circa 0.0026): prima dei cambi " << String (jumpIn (100, 199), 4)
            << ", stereo->mono " << String (jumpIn (200, 299), 4) << ", mono->stereo->mono " << String (jumpIn (300, 399), 4)
            << ", mono->stereo " << String (jumpIn (400, 499), 4) << ", cambio di motore " << String (jumpIn (500, 600), 4)
            << "; latenza finale " << fx->getLatencySamples() << " campioni (RNNoise: 1440)\n";
        return log;
    }


    /** Autotune: intonazione corretta sulla nota della scala, ritardo reale = dichiarato, stereo = mono, valori validi. */
    inline String pitchCorrectorTest()
    {
        String log;
        MidiBuffer midi;
        const AuditionFx::Info* inf = nullptr;
        for (auto& i : AuditionFx::infos()) if (i.kind == AuditionFx::Kind::pitchCorrector) inf = &i;
        if (inf == nullptr) return "Autotune non trovato\n";
        // frequenza in uscita dai passaggi per lo zero (fondamentale dominante: armoniche 1/k^2)
        auto run = [&] (double sr, double inHz, int keyIdx, int scaleIdx, double speedMs, bool stereoDiff, double& outHz, bool& finite, double& cpuPct,
                        int noteMask = -1)
        {
            auto fx = AuditionFx::create (AuditionFx::describe (*inf));
            setParam (*fx, "key", (float) keyIdx); setParam (*fx, "scale", (float) scaleIdx); setParam (*fx, "speed", (float) speedMs);
            if (noteMask >= 0)
                for (int k = 0; k < 12; ++k) setParam (*fx, "note" + String (k), (float) ((noteMask >> k) & 1));
            fx->setRateAndBufferSizeDetails (sr, 256);
            fx->prepareToPlay (sr, 256);
            AudioBuffer<float> b (2, 256);
            std::vector<float> o;
            double ph = 0, secs = 0; finite = true;
            const int n = (int) (sr * 2.0);
            for (int pos = 0; pos + 256 <= n; pos += 256)
            {
                for (int i = 0; i < 256; ++i)
                {
                    ph += inHz / sr;
                    double s = 0; for (int k = 1; k <= 6; ++k) s += std::sin (MathConstants<double>::twoPi * ph * k) / (k * k);
                    b.setSample (0, i, (float) (0.1 * s)); b.setSample (1, i, (float) (0.1 * s * (stereoDiff ? 0.5 : 1.0)));
                }
                const auto t0 = Time::getHighResolutionTicks();
                fx->processBlock (b, midi);
                secs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                for (int i = 0; i < 256; ++i) { o.push_back (b.getSample (0, i)); finite = finite && std::isfinite (b.getSample (0, i)) && std::isfinite (b.getSample (1, i)); }
            }
            int zc = 0; double first = -1, last = -1;
            for (size_t i = (size_t) (0.5 * sr); i < (size_t) (1.9 * sr) && i < o.size(); ++i)
                if (o[i - 1] < 0 && o[i] >= 0)
                {
                    const double t = (double) (i - 1) + o[i - 1] / (o[i - 1] - o[i]);
                    if (first < 0) first = t;
                    last = t; ++zc;
                }
            outHz = zc > 1 ? (zc - 1) * sr / (last - first) : 0.0;
            cpuPct = secs / (n / sr) * 100.0;
        };
        auto centsOff = [] (double hz, double midi) { return hz > 0 ? 1200.0 * std::log2 (hz / (440.0 * std::pow (2.0, (midi - 69.0) / 12.0))) : 999.0; };
        struct Case { double inMidi; int key, scale; double speed; double expectMidi; const char* what; };
        const Case cases[] = { { 60.35, 0, 0, 0.0, 60, "C4 +35 cent, cromatica, istantaneo" },
                               { 63.6, 0, 1, 20.0, 64, "Eb4 +60 cent in C maggiore, 20 ms" },
                               { 61.1, 0, 1, 0.0, 62, "C#4 +10 cent in C maggiore" },
                               { 58.2, 10, 2, -3.0, 58, "A#3 +20 cent in Bb minore, -3 ms" },
                               { 45.4, 3, 1, 0.0, 46, "A2 +40 cent (voce grave) in D# maggiore" } };
        for (double sr : { 48000.0, 44100.0 })
            for (auto& c : cases)
            {
                double hz = 0, cpu = 0; bool fin = true;
                const double inHz = 440.0 * std::pow (2.0, (c.inMidi - 69.0) / 12.0);
                run (sr, inHz, c.key, c.scale, c.speed, false, hz, fin, cpu);
                const double off = centsOff (hz, c.expectMidi);
                log << "Autotune a " << String (sr, 0) << " Hz, " << c.what << ": uscita " << String (off, 1) << " cent dalla nota attesa"
                    << (std::abs (off) <= 3.0 ? "" : "  <-- FUORI") << (fin ? "" : "  VALORI NON VALIDI") << ", CPU " << String (cpu, 2) << " %\n";
            }
        // correzioni ampie (scala personalizzata con la sola nota C): fino a 5 semitoni in su e in giu', anche voce grave
        {
            struct Big { double inMidi, expectMidi; const char* what; };
            const Big big[] = { { 55.0, 60, "G3 -> C4 (+5 semitoni)" }, { 53.0, 48, "F3 -> C3 (-5 semitoni)" },
                                { 43.0, 48, "G2 -> C3 (+5 semitoni, voce grave)" }, { 64.0, 60, "E4 -> C4 (-4 semitoni)" } };
            for (auto& c : big)
            {
                double hz = 0, cpu = 0; bool fin = true;
                run (48000.0, 440.0 * std::pow (2.0, (c.inMidi - 69.0) / 12.0), 0, AuditionFx::PitchCorrector::customScale, 0.0, false, hz, fin, cpu, 1);
                const double off = centsOff (hz, c.expectMidi);
                log << "Autotune, solo la nota C attiva, " << c.what << ": uscita " << String (off, 1) << " cent dalla nota attesa"
                    << (std::abs (off) <= 3.0 ? "" : "  <-- FUORI") << (fin ? "" : "  VALORI NON VALIDI") << "\n";
            }
        }
        // stabilita' sulle note: voce che oscilla sul confine tra due note, e ottave rilevate a tratti (voce graffiata)
        for (int mode = 0; mode < 2; ++mode)
        {
            auto fx = AuditionFx::create (AuditionFx::describe (*inf));
            setParam (*fx, "key", 0.0f); setParam (*fx, "scale", 1.0f); setParam (*fx, "speed", 20.0f);
            fx->setRateAndBufferSizeDetails (48000.0, 64);
            fx->prepareToPlay (48000.0, 64);
            auto* pcx = static_cast<AuditionFx::PitchCorrector*> (fx.get());
            AudioBuffer<float> b (2, 64);
            double ph = 0, last = 0, worst = 0, lastHz = 0;
            int changes = 0, octaves = 0; float lastTarget = -1.0f;
            for (int pos = 0; pos < 144000; pos += 64)
            {
                for (int i = 0; i < 64; ++i)
                {
                    const double t = (pos + i) / 48000.0;
                    // 0: 61 +-0,2 semitoni a 5 Hz (confine tra C e D); 1: 61,6 con cicli alterni accesi ogni 150 ms
                    const double midi = mode == 0 ? 61.0 + 0.2 * std::sin (MathConstants<double>::twoPi * 5.0 * t) : 61.6;
                    ph += 440.0 * std::pow (2.0, (midi - 69.0) / 12.0) / 48000.0;
                    double s = 0; for (int k = 1; k <= 6; ++k) s += std::sin (MathConstants<double>::twoPi * ph * k) / (k * k);
                    if (mode == 1) s += (0.5 + 0.5 * std::tanh (20.0 * std::sin (MathConstants<double>::twoPi * t / 0.3))) * 0.9 * std::sin (MathConstants<double>::pi * ph);
                    b.setSample (0, i, (float) (0.1 * s)); b.setSample (1, i, (float) (0.1 * s));
                }
                fx->processBlock (b, midi);
                const double c = pcx->currentCorrection(), hz = pcx->detectedHz();
                const float tg = pcx->meterC.load();
                if (pos > 24000)
                {
                    worst = jmax (worst, std::abs (c - last));
                    if (tg >= 0 && lastTarget >= 0 && std::abs (tg - lastTarget) > 0.5f && std::abs (std::abs (tg - lastTarget) - 12.0f) > 0.5f) ++changes;
                    if (hz > 0 && lastHz > 0 && std::abs (std::abs (std::log2 (hz / lastHz)) - 1.0) < 0.1) ++octaves;
                }
                last = c; if (tg >= 0) lastTarget = tg; if (hz > 0) lastHz = hz;
            }
            log << "Autotune, " << (mode == 0 ? "voce sul confine tra due note" : "ottave a tratti") << ": cambi di nota " << changes
                << ", salti d'ottava del rilevatore " << octaves << ", scatto massimo della correzione " << String (worst, 3) << " semitoni"
                << (changes <= 2 && worst < 0.2 ? "" : "  <-- INSTABILE") << "\n";
        }
        // acuti intatti mentre corregge: armonica a 13,2 kHz sopra una voce a 220 Hz +40 cent
        {
            auto fx = AuditionFx::create (AuditionFx::describe (*inf));
            setParam (*fx, "speed", 0.0f);
            fx->setRateAndBufferSizeDetails (48000.0, 64);
            fx->prepareToPlay (48000.0, 64);
            AudioBuffer<float> b (2, 64);
            const double f = 220.0 * std::pow (2.0, 0.4 / 12.0), fo = 13200.0;
            double ph = 0, re = 0, im = 0, sumW = 0; const int n0 = 24000, n1 = 72000;
            for (int pos = 0; pos < n1; pos += 64)
            {
                for (int i = 0; i < 64; ++i)
                {
                    ph += f / 48000.0;
                    double s = 0; for (int k = 1; k <= 6; ++k) s += 0.15 * std::sin (MathConstants<double>::twoPi * ph * k) / (k * k);
                    s += 0.02 * std::sin (MathConstants<double>::twoPi * ph * 60.0);
                    b.setSample (0, i, (float) s); b.setSample (1, i, (float) s);
                }
                fx->processBlock (b, midi);
                for (int i = 0; i < 64; ++i)
                    if (const int t = pos + i; t >= n0)
                    {
                        const double wn = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * (t - n0) / (n1 - n0)), a = MathConstants<double>::twoPi * fo * t / 48000.0;
                        re += wn * b.getSample (0, i) * std::cos (a); im += wn * b.getSample (0, i) * std::sin (a); sumW += wn;
                    }
            }
            const double dB = 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / sumW / 0.02 + 1e-9);
            log << "Autotune, acuti durante la correzione: 13,2 kHz a " << String (dB, 2) << " dB"
                << (std::abs (dB) < 0.3 ? "" : "  <-- ACUTI ALTERATI") << "\n";
        }
        // seconda armonica dominante (vocali aperte): l'ottava rilevata deve restare quella vera
        {
            auto fx = AuditionFx::create (AuditionFx::describe (*inf));
            fx->setRateAndBufferSizeDetails (48000.0, 64);
            fx->prepareToPlay (48000.0, 64);
            auto* pcx = static_cast<AuditionFx::PitchCorrector*> (fx.get());
            AudioBuffer<float> b (2, 64);
            const double f = 220.0;
            double ph = 0; int wrong = 0, total = 0;
            for (int pos = 0; pos < 96000; pos += 64)
            {
                for (int i = 0; i < 64; ++i)
                {
                    ph += f / 48000.0;
                    double s = 0; for (int k = 1; k <= 6; ++k) s += (k % 2 == 0 ? 1.0 / k : 0.07) * std::sin (MathConstants<double>::twoPi * ph * k);
                    b.setSample (0, i, (float) (0.2 * s)); b.setSample (1, i, (float) (0.2 * s));
                }
                fx->processBlock (b, midi);
                if (pos > 12000) { ++total; if (std::abs (std::log2 (jmax (1.0, pcx->detectedHz()) / f)) > 0.05) ++wrong; }
            }
            log << "Autotune, seconda armonica dominante: ottava sbagliata nel " << String (100.0 * wrong / jmax (1, total), 1) << "% dei blocchi"
                << (wrong * 50 < total ? "" : "  <-- OTTAVA SBAGLIATA") << "\n";
        }
        // ritardo reale = dichiarato (rumore: niente voce, passa invariato) e stereo
        {
            auto fx = AuditionFx::create (AuditionFx::describe (*inf));
            fx->setRateAndBufferSizeDetails (48000.0, 256);
            fx->prepareToPlay (48000.0, 256);
            AudioBuffer<float> b (2, 256);
            Random rnd (3);
            std::vector<float> in, out;
            for (int pos = 0; pos < 48000; pos += 256)
            {
                for (int i = 0; i < 256; ++i) { const float v = 0.05f * (rnd.nextFloat() * 2.0f - 1.0f); in.push_back (v); b.setSample (0, i, v); b.setSample (1, i, -v); }
                fx->processBlock (b, midi);
                for (int i = 0; i < 256; ++i) out.push_back (b.getSample (0, i) + b.getSample (1, i));
            }
            const int L = fx->getLatencySamples();
            double e = 0, ee = 0, side = 0;
            for (size_t i = 24000; i + (size_t) L < out.size(); ++i) { const double d = (double) out[i] ; side += d * d; }
            auto fx2 = AuditionFx::create (AuditionFx::describe (*inf));
            fx2->setRateAndBufferSizeDetails (48000.0, 256);
            fx2->prepareToPlay (48000.0, 256);
            std::vector<float> o2;
            int voicedBlocks = 0, blocks = 0;
            for (int pos = 0; pos < 48000; pos += 256)
            {
                for (int i = 0; i < 256; ++i) { const float v = in[(size_t) (pos + i)]; b.setSample (0, i, v); b.setSample (1, i, v); }
                fx2->processBlock (b, midi);
                for (int i = 0; i < 256; ++i) o2.push_back (b.getSample (0, i));
                ++blocks; if (static_cast<AuditionFx::EffectBase*> (fx2.get())->meterA.load() >= 0.0f) ++voicedBlocks;
            }
            log << "Autotune, rumore: voce (falsa) rilevata nel " << String (100.0 * voicedBlocks / jmax (1, blocks), 1) << "% dei blocchi\n";
            for (size_t i = 24000; i + (size_t) L < o2.size(); ++i) { const double d = (double) o2[i + (size_t) L] - in[i]; e += d * d; ee += (double) in[i] * in[i]; }
            log << "Autotune, rumore (nessuna voce): latenza dichiarata " << L << " campioni (" << String (L / 48.0, 2) << " ms), differenza dall'ingresso ritardato "
                << String (10.0 * std::log10 ((e + 1e-20) / (ee + 1e-20)), 1) << " dB" << (e < ee * 1e-4 ? "" : "  <-- RITARDO DIVERSO")
                << "; L+R con canali opposti " << String (10.0 * std::log10 (side / (ee + 1e-20) + 1e-20), 1) << " dB (canali indipendenti: atteso molto basso)\n";
        }
        return log;
    }

    /** Controllo a tappeto di tutti gli effetti (--test-fx-audit): ogni comando mosso a meta' ascolto (click), NaN in
        ingresso, buffer diversi, ritardo dichiarato contro quello vero, CPU. "solo" = nome di un effetto, vuoto = tutti. */
    inline String fxAudit (const String& only)
    {
        String log;
        const double sr = 48000.0, tp = MathConstants<double>::twoPi;
        for (auto& info : AuditionFx::infos())
        {
            if (only.isNotEmpty() && ! String (info.name).containsIgnoreCase (only)) continue;
            log << "\n== " << info.name << " ==\n";
            auto fresh = [&] (double rate, int bs) { auto p = AuditionFx::create (AuditionFx::describe (info)); p->setRateAndBufferSizeDetails (rate, bs); p->prepareToPlay (rate, bs); return p; };
            const auto low = [tp] (double t) { return (float) (0.25 * std::sin (tp * 70.0 * t) + 0.1 * std::sin (tp * 400.0 * t)); };
            // 1) click: energia sopra 2,5 kHz attorno alla mossa, contro quella a regime prima e dopo
            const int count = fresh (sr, 480)->getParameters().size();
            struct Hit { String text; double db; };
            std::vector<Hit> hits;
            for (int allOn = 0; allOn < 2; ++allOn)
                for (int k = 0; k < count; ++k)
                {
                    auto fx = fresh (sr, 480);
                    if (allOn) for (auto* q : fx->getParameters()) if (dynamic_cast<AudioParameterBool*> (q) != nullptr) q->setValue (1.0f);
                    auto* p = fx->getParameters()[k];
                    const float def = p->getValue();
                    std::vector<float> moves;
                    if (auto* c = dynamic_cast<AudioParameterChoice*> (p)) { for (int i = 0; i < c->choices.size(); ++i) moves.push_back (c->convertTo0to1 ((float) i)); moves.push_back (def); }
                    else if (dynamic_cast<AudioParameterBool*> (p) != nullptr) moves = { 1.0f - def, def };
                    else moves = { 1.0f, 0.0f, def, 0.5f * (def + 1.0f) };
                    AudioBuffer<float> b (2, 480); MidiBuffer mb;
                    const int seg = 60;   // blocchi per mossa: 0,6 s
                    AuditionFx::Biquad h = AuditionFx::Biquad::pass2 (sr, 2500.0, 0.7071, true);
                    double z[4][2] {};
                    std::vector<float> pk;   // picco sopra 2,5 kHz per blocco
                    for (int blk = 0; blk < seg * (int) (moves.size() + 1); ++blk)
                    {
                        if (blk > 0 && blk % seg == 0) { p->setValueNotifyingHost (moves[(size_t) (blk / seg - 1)]); }
                        for (int i = 0; i < 480; ++i) { const float v = low ((blk * 480 + i) / sr); b.setSample (0, i, v); b.setSample (1, i, 0.8f * v); }
                        fx->processBlock (b, mb);
                        double m = 0;
                        for (int i = 0; i < 480; ++i) { double x = b.getSample (0, i); for (auto& s : z) { const double y = h.b0 * x + s[0]; s[0] = h.b1 * x - h.a1 * y + s[1]; s[1] = h.b2 * x - h.a2 * y; x = y; } m = jmax (m, std::abs (x)); }
                        pk.push_back ((float) m);
                    }
                    double worst = 0; int wi = 0;
                    for (int j = 0; j < (int) moves.size(); ++j)
                    {
                        const int at = (j + 1) * seg;
                        double steady = 1.0e-9, now = 0;
                        for (int i = 20; i < 58; ++i) steady = jmax (steady, (double) pk[(size_t) (at - seg + i)], (double) pk[(size_t) (at + i)]);
                        for (int i = 0; i < 18; ++i) now = jmax (now, (double) pk[(size_t) (at + i)]);
                        if (now > steady * 2.0 && now > worst) { worst = now; wi = j; }
                    }
                    const double db = 20.0 * std::log10 (worst + 1.0e-9);
                    if (db > -66.0) hits.push_back ({ p->getName (40) + " (" + p->getText (wi > 0 ? moves[(size_t) wi - 1] : def, 20) + " -> " + p->getText (moves[(size_t) wi], 20) + (allOn ? ", tutto acceso)" : ")"), db });
                }
            std::sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& b) { return a.db > b.db; });
            log << "comandi " << count << ", con click " << (int) hits.size() << "\n";
            for (auto& x : hits) log << "  click " << String (x.db, 1) << " dBFS  " << x.text << "\n";
            // 2) NaN per un blocco: dopo un secondo il suono deve essere tornato
            auto rnd = [] { return Random (11); };
            {
                auto fx = fresh (sr, 480);
                AudioBuffer<float> b (2, 480); MidiBuffer mb; double before = 0, after = 0; bool finite = true;
                for (int blk = 0; blk < 400; ++blk)
                {
                    for (int i = 0; i < 480; ++i) { const float v = low ((blk * 480 + i) / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
                    if (blk == 200) b.setSample (0, 100, std::numeric_limits<float>::quiet_NaN());
                    fx->processBlock (b, mb);
                    for (int i = 0; i < 480; ++i) { const double v = b.getSample (0, i); if (! std::isfinite (v)) { if (blk > 210) finite = false; continue; } if (blk >= 100 && blk < 200) before += v * v; if (blk >= 300) after += v * v; }
                }
                log << "NaN: " << (finite ? "si riprende" : "RESTA ROTTO") << ", livello " << String (10.0 * std::log10 ((after + 1e-12) / (before + 1e-12)), 2) << " dB\n";
            }
            // 3) buffer da 64 e da 480: stesso suono
            {
                std::vector<float> o[2]; const int sizes[2] = { 64, 480 };
                for (int v = 0; v < 2; ++v)
                {
                    auto fx = fresh (sr, sizes[v]); auto rr = rnd(); MidiBuffer mb; AudioBuffer<float> b (2, sizes[v]);
                    for (int pos = 0; pos + sizes[v] <= 96000; pos += sizes[v])
                    {
                        for (int i = 0; i < sizes[v]; ++i) { const float x = low ((pos + i) / sr) + 0.02f * (rr.nextFloat() - 0.5f); b.setSample (0, i, x); b.setSample (1, i, x); }
                        fx->processBlock (b, mb);
                        for (int i = 0; i < sizes[v]; ++i) o[v].push_back (b.getSample (0, i));
                    }
                }
                double d = 0, s = 1e-12; for (size_t i = 48000; i < jmin (o[0].size(), o[1].size()); ++i) { d += std::pow ((double) o[0][i] - o[1][i], 2.0); s += (double) o[1][i] * o[1][i]; }
                log << "buffer 64 contro 480: differenza " << String (10.0 * std::log10 (d / s + 1e-15), 1) << " dB\n";
            }
            // 4) ritardo vero (correlazione su rumore) contro dichiarato, e CPU
            for (double rate : { 44100.0, 48000.0, 96000.0 })
            {
                auto fx = fresh (rate, 256); auto rr = rnd(); MidiBuffer mb; AudioBuffer<float> b (2, 256);
                const int n = 1 << 17; std::vector<float> in ((size_t) n * 2, 0.0f), out ((size_t) n * 2, 0.0f);
                double cpu = 0;
                for (int pos = 0; pos + 256 <= n; pos += 256)
                {
                    for (int i = 0; i < 256; ++i) { const float x = 0.1f * (rr.nextFloat() - 0.5f); in[(size_t) (pos + i)] = x; b.setSample (0, i, x); b.setSample (1, i, x); }
                    const double t0 = Time::getMillisecondCounterHiRes(); fx->processBlock (b, mb); cpu += Time::getMillisecondCounterHiRes() - t0;
                    for (int i = 0; i < 256; ++i) out[(size_t) (pos + i)] = b.getSample (0, i);
                }
                double bestC = 0, e = 1e-12, ei = 1e-12; int best = 0;
                for (int i = n / 2; i < n / 2 + 24000; ++i) { e += (double) out[(size_t) i] * out[(size_t) i]; ei += (double) in[(size_t) i] * in[(size_t) i]; }
                for (int lag = 0; lag < 9000; ++lag) { double c = 0; for (int i = n / 2; i < n / 2 + 24000; i += 1) c += (double) out[(size_t) i] * in[(size_t) (i - lag)]; if (std::abs (c) > bestC) { bestC = std::abs (c); best = lag; } }
                log << String (rate, 0) << " Hz: ritardo dichiarato " << fx->getLatencySamples() << ", vero " << best << " (certezza " << String (bestC / std::sqrt (e * ei), 2) << "), CPU " << String (cpu / (n / rate * 1000.0) * 100.0, 2) << " %\n";
            }
        }
        return log;
    }

    /** EQ, compressore a banda singola, de-esser e riduzione rumore: controlli mossi senza click (anche con buffer
        piccoli), curva e distorsione del compressore, progetti vecchi invariati, conversione di frequenza pulita. */
    inline String coreEffectsTest()
    {
        String log;
        auto make = [] (AuditionFx::Kind k) -> std::unique_ptr<AudioPluginInstance>
        {
            for (auto& i : AuditionFx::infos()) if (i.kind == k) return AuditionFx::create (AuditionFx::describe (i));
            return nullptr;
        };
        using Sig = std::function<double (double)>;
        using Move = std::function<void (AudioPluginInstance&)>;
        auto run = [] (AudioPluginInstance& fx, double sr, int bs, double secs, const Sig& sig, double moveAt, const Move& move)
        {
            fx.setRateAndBufferSizeDetails (sr, bs);
            fx.prepareToPlay (sr, bs);
            AudioBuffer<float> b (2, bs);
            MidiBuffer mb;
            std::vector<float> o;
            bool moved = false;
            for (int pos = 0; pos < (int) (secs * sr); pos += bs)
            {
                if (! moved && moveAt > 0 && pos >= moveAt * sr) { move (fx); moved = true; }
                for (int i = 0; i < bs; ++i) { const float v = (float) sig ((pos + i) / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
                fx.processBlock (b, mb);
                for (int i = 0; i < bs; ++i) o.push_back (b.getSample (0, i));
            }
            return o;
        };
        const double tp = MathConstants<double>::twoPi;
        // click: picco sopra 2,5 kHz (tre passa-alto in serie) attorno alla mossa; il segnale ha solo 70 e 400 Hz
        auto clickDb = [] (const std::vector<float>& o, double sr, double at)
        {
            AuditionFx::Biquad h = AuditionFx::Biquad::pass2 (sr, 2500.0, 0.7071, true);
            double s[4][2] {}, pk = 0.0;
            for (size_t i = 0; i < o.size(); ++i)
            {
                double x = o[i];
                for (auto& z : s) { const double y = h.b0 * x + z[0]; z[0] = h.b1 * x - h.a1 * y + z[1]; z[1] = h.b2 * x - h.a2 * y; x = y; }
                if (i > (size_t) (at * sr) - 200 && i < (size_t) ((at + 0.1) * sr)) pk = jmax (pk, std::abs (x));
            }
            return 20.0 * std::log10 (pk + 1.0e-9);
        };
        auto reportAt = [&log] (const String& what, double db, double limit)
        { log << what << ": click " << String (db, 1) << " dBFS" << (db < limit ? "" : "  <-- CLICK") << "\n"; };
        const Sig low = [tp] (double t) { return 0.25 * std::sin (tp * 70.0 * t) + 0.1 * std::sin (tp * 400.0 * t); };
        auto report = [&log] (const String& what, double db)
        { log << what << ": click " << String (db, 1) << " dBFS" << (db < -80.0 ? "" : "  <-- CLICK") << "\n"; };
        for (int bs : { 64, 480 })
        {
            auto eq = make (AuditionFx::Kind::parametricEQ);
            setParam (*eq, "b1On", 1.0f); setParam (*eq, "b1Freq", 80.0f); setParam (*eq, "b1Gain", 12.0f);
            report ("EQ, banda da +12 a -12 dB, buffer " + String (bs), clickDb (run (*eq, 48000.0, bs, 1.5, low, 1.0, [] (AudioPluginInstance& f) { setParam (f, "b1Gain", -12.0f); }), 48000.0, 1.0));
            auto co = make (AuditionFx::Kind::compressor);
            report ("Compressore, guadagno da 0 a -12 dB, buffer " + String (bs), clickDb (run (*co, 48000.0, bs, 1.5, low, 1.0, [] (AudioPluginInstance& f) { setParam (f, "gain", -12.0f); }), 48000.0, 1.0));
        }
        {
            // de-esser: "s" fissa a 7 kHz, si passa a "Tutto il segnale". Il salto massimo tra campioni non deve crescere
            auto de = make (AuditionFx::Kind::deesser);
            const auto o = run (*de, 48000.0, 64, 1.5, [tp] (double t) { return 0.2 * std::sin (tp * 200.0 * t) + 0.02 * std::sin (tp * 7000.0 * t); }, 1.0,
                                [] (AudioPluginInstance& f) { setParam (f, "listen", 1.0f); });
            double before = 0, at = 0;
            for (size_t i = 40000; i < 52000; ++i) { const double d = std::abs ((double) o[i] - o[i - 1]); (i < 47900 ? before : at) = jmax (i < 47900 ? before : at, d); }
            log << "De-esser, ascolto acceso: salto massimo " << String (at / before, 2) << " volte quello di prima" << (at < before * 1.3 ? "" : "  <-- CLICK") << "\n";
        }
        {
            // voce profonda: guadagno e intensita' a zero senza click; voce a 70 Hz senza ruvidita' (energia fuori dalle armoniche)
            auto vp = make (AuditionFx::Kind::deepener);
            reportAt ("Voce profonda, guadagno da 0 a -12 dB", clickDb (run (*vp, 48000.0, 480, 1.5, low, 1.0, [] (AudioPluginInstance& f) { setParam (f, "gain", -12.0f); }), 48000.0, 1.0), -60.0);
            auto vz = make (AuditionFx::Kind::deepener);
            setParam (*vz, "amount", 50.0f);
            reportAt ("Voce profonda, intensita' da 50 a 0%", clickDb (run (*vz, 48000.0, 480, 1.5, low, 1.0, [] (AudioPluginInstance& f) { setParam (f, "amount", 0.0f); }), 48000.0, 1.0), -60.0);
            auto vg = make (AuditionFx::Kind::deepener);
            setParam (*vg, "amount", 50.0f);
            const auto o = run (*vg, 48000.0, 480, 3.5, [tp] (double t) { double s = 0; for (int k = 1; k <= 20; ++k) s += std::sin (tp * 70.0 * k * t + 0.7 * k * k) / k; return 0.12 * s; }, -1.0, {});
            const double f0 = 70.0 * std::pow (2.0, -0.5 / 12.0); const int n0 = 48000, len = 96000;
            double tot = 0, sw = 0, harm = 0;
            for (int i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos (tp * i / len), x = w * o[(size_t) (n0 + i)]; tot += x * x; sw += w * w; }
            for (int k = 1; k <= 20; ++k)
            {
                double re = 0, im = 0;
                for (int i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos (tp * i / len), a = tp * f0 * k * i / 48000.0; re += w * o[(size_t) (n0 + i)] * std::cos (a); im += w * o[(size_t) (n0 + i)] * std::sin (a); }
                harm += 0.5 * (re * re + im * im) * 4.0 / ((double) len * len * 0.25) * sw;
            }
            const double rough = 10.0 * std::log10 (std::abs (tot - harm) / tot + 1e-9);
            log << "Voce profonda, voce a 70 Hz: ruvidita' " << String (rough, 1) << " dB" << (rough < -35.0 ? "" : "  <-- RUVIDA") << "\n";
        }
        // compressore: seno a -8 dBFS, soglia -20, 4:1 -> uscita -17 dBFS senza distorsione
        for (double f : { 60.0, 200.0 })
        {
            auto co = make (AuditionFx::Kind::compressor);
            setParam (*co, "threshold", -20.0f); setParam (*co, "ratio", 4.0f); setParam (*co, "attack", 1.0f); setParam (*co, "release", 30.0f);
            const auto o = run (*co, 48000.0, 480, 2.0, [tp, f] (double t) { return 0.398107 * std::sin (tp * f * t); }, -1.0, {});
            double re = 0, im = 0, e = 0; const int n0 = 48000, len = 48000;   // cicli interi: altrimenti la misura stessa sembra distorsione
            for (int i = 0; i < len; ++i) { const double a = tp * f * (n0 + i) / 48000.0, x = o[(size_t) (n0 + i)]; re += x * std::sin (a); im += x * std::cos (a); }
            re *= 2.0 / len; im *= 2.0 / len;
            for (int i = 0; i < len; ++i) { const double a = tp * f * (n0 + i) / 48000.0, d = o[(size_t) (n0 + i)] - re * std::sin (a) - im * std::cos (a); e += d * d; }
            const double amp = std::sqrt (re * re + im * im), out = 20.0 * std::log10 (amp), thd = 10.0 * std::log10 (2.0 * e / len / (amp * amp) + 1e-14);
            log << "Compressore a " << String (f, 0) << " Hz: uscita " << String (out, 2) << " dBFS (attesa -17), distorsione " << String (thd, 1) << " dB"
                << (std::abs (out + 17.0) < 0.1 && thd < -80.0 ? "" : "  <-- FUORI CURVA O DISTORTO") << "\n";
        }
        {
            // progetto salvato prima del rilevatore pulito: resta classico
            auto co = make (AuditionFx::Kind::compressor);
            XmlElement x ("BMLIVE_AUDITIONFX");
            x.setAttribute ("threshold", -30.0);
            MemoryBlock mb; AudioProcessor::copyXmlToBinary (x, mb);
            co->setStateInformation (mb.getData(), (int) mb.getSize());
            auto isClean = [] (AudioPluginInstance& f) { for (auto* q : f.getParameters()) if (q->getName (64) == "Rilevatore pulito") return q->getValue() > 0.5f; return false; };
            const bool oldClassic = ! isClean (*co);
            // un progetto nuovo invece lo conserva acceso
            auto c1 = make (AuditionFx::Kind::compressor), c2 = make (AuditionFx::Kind::compressor);
            MemoryBlock now; c1->getStateInformation (now);
            c2->setStateInformation (now.getData(), (int) now.getSize());
            log << "Compressore: progetto vecchio " << (oldClassic ? "classico" : "pulito") << ", progetto nuovo " << (isClean (*c2) ? "pulito" : "classico")
                << (oldClassic && isClean (*c2) ? "" : "  <-- RILEVATORE SBAGLIATO") << "\n";
        }
        {
            // misure IN e OUT della finestra: picco vero per canale (seno a -12 dBFS a sinistra, -30 a destra, guadagno -6)
            auto w = make (AuditionFx::Kind::wider);
            setParam (*w, "gain", -6.0f); setParam (*w, "width", 100.0f);
            auto* e = static_cast<AuditionFx::EffectBase*> (w.get());
            w->prepareToPlay (48000.0, 480);
            ++e->editorsOpen;
            AudioBuffer<float> b (2, 480); MidiBuffer mb;
            for (int blk = 0; blk < 100; ++blk)
            {
                if (blk == 50) for (auto* a : { &e->chIn[0], &e->chIn[1], &e->chOut[0], &e->chOut[1] }) a->store (0.0f);
                for (int i = 0; i < 480; ++i) { const double s = std::sin (tp * 1000.0 * (blk * 480 + i) / 48000.0); b.setSample (0, i, (float) (0.251189 * s)); b.setSample (1, i, (float) (0.0316228 * s)); }
                w->processBlock (b, mb);
            }
            --e->editorsOpen;
            auto d = [] (std::atomic<float>& a) { return Decibels::gainToDecibels (a.load(), -100.0f); };
            const float l = d (e->chIn[0]), r = d (e->chIn[1]), o = d (e->chOut[0]);
            log << "Misure IN/OUT: IN S " << String (l, 2) << " (atteso -12), IN D " << String (r, 2) << " (atteso -30), OUT S " << String (o, 2) << " (atteso -18)"
                << (std::abs (l + 12.0f) < 0.1f && std::abs (r + 30.0f) < 0.1f && std::abs (o + 18.0f) < 0.3f ? "" : "  <-- MISURA FALSA") << "\n";
        }
        // riduzione rumore a 44,1 e 96 kHz: 15 kHz intatti e ritardo vero = dichiarato (motore spettrale, intensita' leggera)
        for (double sr : { 44100.0, 96000.0 })
        {
            auto nr = make (AuditionFx::Kind::denoise);
            setParam (*nr, "engine", 2.0f); setParam (*nr, "intensity", 0.0f);
            const auto o = run (*nr, sr, 256, 3.0, [tp] (double t) { return 0.05 * std::sin (tp * 1000.0 * t) + 0.05 * std::sin (tp * 15000.0 * t); }, -1.0, {});
            auto level = [&] (double f)
            {
                double re = 0, im = 0, sw = 0; const int n0 = (int) (2.0 * sr), len = (int) (0.9 * sr);
                for (int i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos (tp * i / len), a = tp * f * i / sr; re += w * o[(size_t) (n0 + i)] * std::cos (a); im += w * o[(size_t) (n0 + i)] * std::sin (a); sw += w; }
                return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / sw / 0.05 + 1e-9);
            };
            const double diff = level (15000.0) - level (1000.0), alias = level (sr < 48000.0 ? 48000.0 - 44100.0 + 15000.0 : 17000.0);
            log << "Riduzione rumore a " << String (sr, 0) << " Hz: 15 kHz rispetto a 1 kHz " << String (diff, 2) << " dB, sporco " << String (alias, 1) << " dB"
                << (std::abs (diff) < 0.5 ? "" : "  <-- ACUTI PERSI") << "\n";
        }
        return log;
    }

    /** Rete della voce: tante righe insieme (mulAddRows) = una riga per volta (mulAdd), fino all'ultimo bit. */
    inline String voiceNetRowsTest()
    {
        Random rnd (5);
        int bad = 0, done = 0;
        auto compare = [&] (auto simd)
        {
            using S = decltype (simd);
            for (int out : { 8, 16, 24, 40, 48, 120, 240 }) for (int in : { 1, 5, 16, 80 }) for (int rows : { 1, 5, 6, 7, 24, 47 })
            {
                VoiceNet::detail::Mat m; m.init (in, out);
                const int sx = in + 3, sy = out + 8;   // righe distanziate: gli spazi in mezzo non si toccano
                std::vector<float> x ((size_t) (rows * sx)), a ((size_t) (rows * sy)), b;
                for (auto* v : { &m.w, &x, &a }) for (auto& f : *v) f = rnd.nextFloat() - 0.5f;
                b = a;
                S::mulAddRows (m, rows, x.data(), sx, a.data(), sy);
                for (int f = 0; f < rows; ++f) S::mulAdd (m.w.data(), m.pad, in, x.data() + f * sx, b.data() + f * sy);
                ++done; if (std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) != 0) ++bad;
            }
        };
        compare (VoiceNet::detail::Base {});
       #if VN_AVX2
        if (VoiceNet::detail::hasAvx2()) compare (VoiceNet::detail::Avx2 {});
       #endif
        return "Righe insieme e una per volta: " + String (done) + " prove, diverse " + String (bad) + (bad == 0 ? "  ok\n" : "  <-- ERRORE\n");
    }

    /** Restauro voce: bande ricostruite su una voce "al telefono", ritardo reale = dichiarato, valori validi, CPU. */
    inline String voiceRestoreTest();
    /** Togli riverbero: a Quantita' 0 esce l'ingresso ritardato della latenza dichiarata, blocchi diversi stesso suono,
        canali separati, ascolto senza click, valori non validi, silenzio leggero. */
    inline String dereverbTest()
    {
        String log; MidiBuffer mb;
        auto fresh = [] (double sr, int bs, float amount)
        {
            std::unique_ptr<AudioPluginInstance> fx;
            for (auto& i : AuditionFx::infos()) if (i.kind == AuditionFx::Kind::dereverb) fx = AuditionFx::create (AuditionFx::describe (i));
            setParam (*fx, "amount", amount); fx->setRateAndBufferSizeDetails (sr, bs); fx->prepareToPlay (sr, bs); return fx;
        };
        const double tp = MathConstants<double>::twoPi;
        auto voice = [tp] (double t, int c) { double s = 0; const double e = 0.5 - 0.5 * std::cos (tp * 3.0 * t); for (int k = 1; k < 20; ++k) s += std::sin (tp * (c == 0 ? 130.0 : 197.0) * k * t + k * k) / k; return (float) (0.08 * e * s); };
        auto render = [&] (AudioPluginInstance& fx, double sr, int bs, double secs, std::vector<float> (&o)[2], const std::function<void (int)>& before = {})
        {
            AudioBuffer<float> b (2, bs);
            for (int pos = 0; pos + bs <= (int) (secs * sr); pos += bs)
            {
                if (before) before (pos);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) b.setSample (c, i, voice ((pos + i) / sr, c));
                fx.processBlock (b, mb);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) o[c].push_back (b.getSample (c, i));
            }
        };
        for (double sr : { 48000.0, 44100.0, 96000.0 })
        {
            auto fx = fresh (sr, 256, 0.0f); std::vector<float> o[2]; render (*fx, sr, 256, 3.0, o);
            const int L = fx->getLatencySamples(); double d = 0, s = 1e-12;
            for (size_t i = (size_t) sr; i < o[0].size(); ++i) for (int c = 0; c < 2; ++c) { const double x = voice (((double) i - L) / sr, c); d += std::pow (o[c][i] - x, 2.0); s += x * x; }
            const double e = 10.0 * std::log10 (d / s + 1e-15);
            log << "Togli riverbero a " << String (sr, 0) << " Hz, Quantita' 0: ritardo dichiarato " << L << " (" << String (1000.0 * L / sr, 1) << " ms), differenza dall'ingresso " << String (e, 1) << " dB" << (e < -60.0 ? "" : "  <-- RITARDO DIVERSO") << "\n";
        }
        {
            std::vector<float> a[2], z[2]; auto f1 = fresh (48000.0, 64, 85.0f), f2 = fresh (48000.0, 1000, 85.0f); render (*f1, 48000.0, 64, 3.0, a); render (*f2, 48000.0, 1000, 3.0, z);
            double d = 0, s = 1e-12; for (size_t i = 0; i < jmin (a[0].size(), z[0].size()); ++i) for (int c = 0; c < 2; ++c) { d += std::pow ((double) a[c][i] - z[c][i], 2.0); s += (double) z[c][i] * z[c][i]; }
            const double e = 10.0 * std::log10 (d / s + 1e-15); log << "Togli riverbero, blocchi da 64 e da 1000: differenza " << String (e, 1) << " dB" << (e < -60.0 ? "" : "  <-- DIVERSI") << "\n";
        }
        {
            auto fx = fresh (48000.0, 480, 85.0f); AudioBuffer<float> b (2, 480); bool fin = true; double tail = 0.0;
            for (int blk = 0; blk < 500; ++blk)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) b.setSample (c, i, blk == 50 && i == 100 ? std::numeric_limits<float>::quiet_NaN() : blk == 60 ? 1.0e20f : voice ((blk * 480 + i) / 48000.0, c));
                fx->processBlock (b, mb);
                if (blk > 70) for (int i = 0; i < 480; ++i) { fin = fin && std::isfinite (b.getSample (0, i)); tail = jmax (tail, (double) std::abs (b.getSample (0, i))); }
            }
            log << "Togli riverbero dopo valori non validi: " << (fin && tail > 0.01 && tail < 4.0 ? "si riprende" : "NON SI RIPRENDE  <-- ERRORE") << "\n";
            auto cpu = [&] (bool sound) { double t = 0; for (int blk = 0; blk < 600; ++blk) { for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) b.setSample (c, i, sound ? voice ((blk * 480 + i) / 48000.0, c) : 0.0f); const auto t0 = Time::getHighResolutionTicks(); fx->processBlock (b, mb); if (blk >= 300) t += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0); } return t / 3.0 * 100.0; };
            const double on = cpu (true), off = cpu (false); log << "Togli riverbero, CPU stereo con voce " << String (on, 2) << " %, nel silenzio " << String (off, 2) << " %" << (off < 0.5 ? "" : "  <-- SVEGLIO NEL SILENZIO") << "\n";
        }
        return log;
    }

    /** Restauro voce: vedi sopra. */
    inline String voiceRestoreTest()
    {
        String log;
        MidiBuffer midi;
        const AuditionFx::Info* inf = nullptr;
        for (auto& i : AuditionFx::infos()) if (i.kind == AuditionFx::Kind::voiceRestore) inf = &i;
        if (inf == nullptr) return "Restauro voce non trovato  <-- ERRORE\n";
        auto bandDb = [] (const std::vector<float>& v, size_t from, double sr, double f0, double f1)
        {
            const int order = 12, N = 1 << order; dsp::FFT fft (order);
            std::vector<float> buf ((size_t) N * 2); double s = 0; int fr = 0;
            for (size_t p = from; p + (size_t) N <= v.size(); p += (size_t) N, ++fr)
            {
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int i = 0; i < N; ++i) buf[(size_t) i] = v[p + (size_t) i] * (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
                fft.performRealOnlyForwardTransform (buf.data(), true);
                for (int k = (int) (f0 * N / sr); k <= (int) (f1 * N / sr); ++k) s += (double) buf[(size_t) (2 * k)] * buf[(size_t) (2 * k)] + (double) buf[(size_t) (2 * k + 1)] * buf[(size_t) (2 * k + 1)];
            }
            return 10.0 * std::log10 (s / jmax (1, fr) + 1e-30);
        };
        for (double sr : { 48000.0, 44100.0, 96000.0 })
        {
            // voce sintetica (sillabe da 250 ms, fondamentale 110-140 Hz) passata da un "telefono" (300-3400 Hz)
            const int n = (int) (sr * 8.0);
            std::vector<float> x ((size_t) n);
            {
                Random rnd (5);
                double ph = 0; juce::IIRFilter h1, h2, l1, l2;
                h1.setCoefficients (IIRCoefficients::makeHighPass (sr, 300.0, 0.54)); h2.setCoefficients (IIRCoefficients::makeHighPass (sr, 300.0, 1.31));
                l1.setCoefficients (IIRCoefficients::makeLowPass (sr, 3400.0, 0.54)); l2.setCoefficients (IIRCoefficients::makeLowPass (sr, 3400.0, 1.31));
                for (int i = 0; i < n; ++i)
                {
                    const double t = i / sr, syl = std::fmod (t, 0.25) / 0.25;
                    const double env = syl < 0.8 ? std::sin (MathConstants<double>::pi * syl / 0.8) : 0.0;
                    const double f0 = 110.0 + 30.0 * std::sin (t * 1.3);
                    ph += f0 / sr; ph -= std::floor (ph);
                    const double v = (2.0 * ph - 1.0) * 0.6 + (syl > 0.85 ? 0.3 * (rnd.nextFloat() * 2.0f - 1.0f) : 0.0);
                    x[(size_t) i] = (float) (0.3 * (env * v + (syl > 0.85 ? v : 0.0)));
                    x[(size_t) i] = l2.processSingleSampleRaw (l1.processSingleSampleRaw (h2.processSingleSampleRaw (h1.processSingleSampleRaw (x[(size_t) i]))));
                }
            }
            for (int algo : { 3, 0 })
            {
                auto fx = AuditionFx::create (AuditionFx::describe (*inf));
                auto* vr = dynamic_cast<AuditionFx::VoiceRestore*> (fx.get());
                AuditionFx::EffectBase::setReal (*vr->algo, (float) algo);
                fx->setRateAndBufferSizeDetails (sr, 256);
                fx->prepareToPlay (sr, 256);
                AudioBuffer<float> b (2, 256);
                std::vector<float> out; bool fin = true; double secs = 0;
                for (int pos = 0; pos + 256 <= n; pos += 256)
                {
                    for (int i = 0; i < 256; ++i) { b.setSample (0, i, x[(size_t) (pos + i)]); b.setSample (1, i, x[(size_t) (pos + i)]); }
                    const auto t0 = Time::getHighResolutionTicks();
                    fx->processBlock (b, midi);
                    secs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                    for (int i = 0; i < 256; ++i) { const float v = b.getSample (0, i); fin = fin && std::isfinite (v) && std::abs (v) < 8.0f; out.push_back (v); }
                }
                const size_t from = (size_t) (sr * 4.0);
                const double mid = bandDb (out, from, sr, 800, 2500), lo = bandDb (out, from, sr, 100, 250), hi = bandDb (out, from, sr, 4500, 9000);
                const double loIn = bandDb (x, from, sr, 100, 250), hiIn = bandDb (x, from, sr, 4500, 9000), midIn = bandDb (x, from, sr, 800, 2500);
                const bool ok = lo - mid > -25.0 && hi - mid > -35.0 && fin;
                log << "Restauro voce a " << String (sr, 0) << " Hz, " << (algo == 3 ? "Solo ricostruzione" : "Studio") << ": bassi 100-250 Hz "
                    << String (loIn - midIn, 1) << " -> " << String (lo - mid, 1) << " dB, alti 4,5-9 kHz " << String (hiIn - midIn, 1) << " -> " << String (hi - mid, 1)
                    << " dB (rispetto ai medi)" << (ok ? "" : "  <-- NON RICOSTRUITO") << (fin ? "" : "  VALORI NON VALIDI") << ", CPU " << String (secs / (n / sr) * 100.0, 2) << " %; "
                    << vr->statusText() << "\n";
            }
        }
        // Mix 0%: esce l'originale, ritardato esattamente della latenza dichiarata; L e R diversi restano separati
        {
            auto fx = AuditionFx::create (AuditionFx::describe (*inf));
            auto* vr = dynamic_cast<AuditionFx::VoiceRestore*> (fx.get());
            AuditionFx::EffectBase::setReal (*vr->mix, 0.0f);
            fx->setRateAndBufferSizeDetails (48000.0, 256);
            fx->prepareToPlay (48000.0, 256);
            AudioBuffer<float> b (2, 256);
            Random rnd (9);
            std::vector<float> inL, inR, oL, oR;
            for (int pos = 0; pos < 48000 * 3; pos += 256)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float l = 0.1f * (rnd.nextFloat() * 2.0f - 1.0f), r = 0.2f * (float) std::sin ((pos + i) * 0.031);
                    inL.push_back (l); inR.push_back (r); b.setSample (0, i, l); b.setSample (1, i, r);
                }
                fx->processBlock (b, midi);
                for (int i = 0; i < 256; ++i) { oL.push_back (b.getSample (0, i)); oR.push_back (b.getSample (1, i)); }
            }
            const int L = fx->getLatencySamples();
            double e = 0, ee = 0;
            for (size_t i = 48000; i + (size_t) L < oL.size(); ++i)
            {
                const double dl = oL[i + (size_t) L] - inL[i], dr = oR[i + (size_t) L] - inR[i];
                e += dl * dl + dr * dr; ee += (double) inL[i] * inL[i] + (double) inR[i] * inR[i];
            }
            log << "Restauro voce, Mix 0%: latenza dichiarata " << L << " campioni (" << String (L / 48.0, 1) << " ms), differenza dall'ingresso ritardato "
                << String (10.0 * std::log10 ((e + 1e-20) / (ee + 1e-20)), 1) << " dB" << (e < ee * 1e-6 ? "" : "  <-- RITARDO DIVERSO") << "\n";
        }
        return log;
    }

    /** Voce profonda: intonazione, ritardo reale = dichiarato, nessun valore non valido, CPU. */
    inline String voiceDeepenerTest()
    {
        String log;
        MidiBuffer midi;
        for (double sr : { 48000.0, 44100.0 })
        {
            auto fx = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[9]));
            setParam (*fx, "amount", 46.0f);
            setParam (*fx, "mode", 1.0f);
            fx->setRateAndBufferSizeDetails (sr, 256);
            fx->prepareToPlay (sr, 256);
            // voce sintetica a sillabe (140 Hz) per 6 s
            const int n = (int) (sr * 6);
            std::vector<float> in ((size_t) n), out ((size_t) n);
            Random rnd (4);
            for (int i = 0; i < n; ++i)
            {
                double s = 0; for (int k = 1; k * 140 < 6000; ++k) s += std::sin (MathConstants<double>::twoPi * 140.0 * k * i / sr + k) / k;
                // sillabe nette: 120 ms di voce ogni 300 ms, rampe da 3 ms (attacchi precisi per misurare il ritardo)
                const double t = std::fmod (i / sr, 0.3);
                const double env = t < 0.003 ? t / 0.003 : t < 0.117 ? 1.0 : t < 0.12 ? (0.12 - t) / 0.003 : 0.0;
                in[(size_t) i] = (float) (0.05 * s * env);
            }
            AudioBuffer<float> b (2, 256);
            double cpu = 0; bool finite = true;
            auto* vdp = dynamic_cast<AuditionFx::VoiceDeepener*> (fx.get());
            double dSum = 0, dMinS = 1e9, dMaxS = 0; int dN = 0;
            for (int pos = 0; pos + 256 <= n; pos += 256)
            {
                for (int i = 0; i < 256; ++i) { b.setSample (0, i, in[(size_t) (pos + i)]); b.setSample (1, i, in[(size_t) (pos + i)]); }
                const auto t0 = Time::getHighResolutionTicks();
                fx->processBlock (b, midi);
                cpu += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                for (int i = 0; i < 256; ++i) { out[(size_t) (pos + i)] = b.getSample (0, i); finite = finite && std::isfinite (b.getSample (0, i)); }
                if (pos > sr) { const double d = vdp->currentDelay(); dSum += d; dMinS = jmin (dMinS, d); dMaxS = jmax (dMaxS, d); ++dN; }
            }
            // ritardo dagli inviluppi da 1 ms
            auto envOf = [] (const std::vector<float>& v, int w) { std::vector<double> e; for (size_t i = 0; i + (size_t) w <= v.size(); i += (size_t) w) { double s = 0; for (int k = 0; k < w; ++k) s += v[i + (size_t) k] * v[i + (size_t) k]; e.push_back (std::sqrt (s)); } return e; };
            const int w = (int) (sr / 1000.0);
            auto ei = envOf (in, w), eo = envOf (out, w);
            int best = 0; double bc = -1;
            for (int lag = 0; lag < 60; ++lag) { double c = 0; for (size_t i = 0; i + (size_t) lag < eo.size(); ++i) c += ei[i] * eo[i + (size_t) lag]; if (c > bc) { bc = c; best = lag; } }
            // intonazione: sinusoide 200 Hz
            fx->prepareToPlay (sr, 256);
            std::vector<float> so;
            for (int pos = 0; pos < (int) (sr * 3); pos += 256)
            {
                for (int i = 0; i < 256; ++i) { const float v = 0.1f * (float) std::sin (MathConstants<double>::twoPi * 200.0 * (pos + i) / sr); b.setSample (0, i, v); b.setSample (1, i, v); }
                fx->processBlock (b, midi);
                for (int i = 0; i < 256; ++i) so.push_back (b.getSample (0, i));
            }
            int zc = 0; for (size_t i = (size_t) sr + 1; i < (size_t) (2.5 * sr); ++i) if (so[i - 1] < 0 && so[i] >= 0) ++zc;
            log << "Voce profonda a " << String (sr, 0) << " Hz (46%, Incisiva): intonazione " << String (zc / 1.5 / 200.0, 4) << " (atteso "
                << String (std::pow (2.0, -0.46 / 12.0), 4) << "), ritardo interno medio " << String (dSum / jmax (1, dN) * 1000.0 / sr, 1) << " ms (da "
                << String (dMinS * 1000.0 / sr, 1) << " a " << String (dMaxS * 1000.0 / sr, 1) << ") + 1 ms dei filtri, dagli inviluppi " << best << " ms (falsato dal livellamento), dichiarato " << String (fx->getLatencySamples() * 1000.0 / sr, 1)
                << " ms, valori validi " << (finite ? "si'" : "NO") << ", CPU stereo " << String (cpu / (n / sr) * 100.0, 2) << "%\n";
        }
        return log;
    }

    /** Costo di creazione della riduzione rumore: tempo e memoria per istanza, per motore. */
    inline String nrCreationTest()
    {
        String log;
        for (int mode = 0; mode < 4; ++mode)
            for (int chans = 0; chans < 2; ++chans)
            {
                std::vector<std::unique_ptr<AudioPluginInstance>> v;
                const double m0 = bqProcessMemoryMB();
                const double t0 = Time::getMillisecondCounterHiRes();
                for (int i = 0; i < 4; ++i)
                {
                    auto nr = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[8]));
                    setParam (*nr, "engine", (float) mode);
                    setParam (*nr, "channels", (float) chans);
                    nr->setRateAndBufferSizeDetails (48000.0, 256);
                    nr->prepareToPlay (48000.0, 256);
                    v.push_back (std::move (nr));
                }
                const double ms = (Time::getMillisecondCounterHiRes() - t0) / 4.0, mb = (bqProcessMemoryMB() - m0) / 4.0;
                log << "Riduzione rumore " << (mode == 0 ? "DeepFilterNet" : mode == 1 ? "RNNoise" : mode == 2 ? "Spettrale" : "Voce rapida") << (chans == 0 ? " stereo" : " mono")
                    << " (motori creati " << dynamic_cast<AuditionFx::NoiseReduction*> (v[0].get())->numEnginesCreated() << ")"
                    << ": creazione " << String (ms, 1) << " ms, memoria " << String (mb, 1) << " MB per istanza\n";
            }
        return log;
    }

    /** Silenzio: riduzione rumore "congelata" e tracce in pausa. Stesso risultato, meno CPU. */
    inline String silenceTest()
    {
        String log;
        MidiBuffer midi;
        auto signalAt = [] (int64 k, Random& rnd)
        {
            return (rnd.nextFloat() - 0.5f) * 0.05f + 0.2f * (float) std::sin (k * 0.05);
        };
        // 1) riduzione rumore da sola: 1 s segnale, 3 s silenzio digitale, 2 s segnale
        {
            std::unique_ptr<AudioPluginInstance> fx[2];
            double silentSecs[2] {};
            std::vector<float> out[2], input;
            bool frozenSeen = false;
            for (int f = 0; f < 2; ++f)
            {
                fx[f] = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[8]));
                fx[f]->setRateAndBufferSizeDetails (48000.0, 256);
                fx[f]->prepareToPlay (48000.0, 256);
                auto* nr = dynamic_cast<AuditionFx::NoiseReduction*> (fx[f].get());
                if (nr == nullptr || ! nr->isAvailable()) return "Riduzione rumore non disponibile\n";
                nr->freezeWhenSilent = f == 0;
                Random rnd (5);
                AudioBuffer<float> b (2, 256);
                int64 k = 0;
                for (int bl = 0; bl < 48000 * 6 / 256; ++bl)
                {
                    const bool silent = bl >= 187 && bl < 750;
                    for (int i = 0; i < 256; ++i, ++k)
                    {
                        const float x = silent ? 0.0f : signalAt (k, rnd);
                        b.setSample (0, i, x); b.setSample (1, i, x);
                        if (f == 0) input.push_back (x);
                    }
                    const auto t0 = Time::getHighResolutionTicks();
                    fx[f]->processBlock (b, midi);
                    if (silent) silentSecs[f] += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                    if (f == 0 && silent && nr->isFrozen()) frozenSeen = true;
                    for (int i = 0; i < 256; ++i) out[f].push_back (b.getSample (0, i));
                }
            }
            // dopo la ripresa (ultimo secondo): ritardo misurato (correlazione con l'ingresso) e livello, con e senza congelamento
            auto measure = [&] (const std::vector<float>& o, int& lag, double& rms)
            {
                const int from = 48000 * 5, to = 48000 * 6 - 4000;
                double best = -1.0e30; lag = 0;
                for (int L = 1500; L <= 2400; ++L)
                {
                    double s = 0;
                    for (int i = from; i < to; i += 2) s += (double) o[(size_t) i] * input[(size_t) (i - L)];
                    if (s > best) { best = s; lag = L; }
                }
                double e = 0; for (int i = from; i < to; ++i) e += (double) o[(size_t) i] * o[(size_t) i];
                rms = std::sqrt (e / (to - from));
            };
            int lag0 = 0, lag1 = 0; double rms0 = 0, rms1 = 0;
            measure (out[0], lag0, rms0);
            measure (out[1], lag1, rms1);
            log << "Riduzione rumore nel silenzio (3 s): CPU " << String (silentSecs[1] / 3.0 * 100.0, 2) << "% -> " << String (silentSecs[0] / 3.0 * 100.0, 2)
                << "% (congelata: " << (frozenSeen ? "si'" : "NO") << "); dopo la ripresa: ritardo " << lag0 << " campioni (senza congelamento "
                << lag1 << ", dichiarato " << fx[0]->getLatencySamples() << "), livello " << String (Decibels::gainToDecibels ((float) rms0), 1)
                << " dB (senza " << String (Decibels::gainToDecibels ((float) rms1), 1) << " dB)\n";
        }
        // 2) motore: 4 tracce (10 compressori multibanda + EQ), 1 s segnale, 4 s silenzio, 1 s segnale
        {
            double silentSecs[2] {};
            std::vector<float> out[2];
            int asleepSeen = 0;
            float firstAfter = 0.0f;
            for (int sl = 0; sl < 2; ++sl)
            {
                AudioPluginFormatManager fm;
                AudioEngine engine (fm);
                engine.prepareForTest (48000.0, 256, 2, 2);
                engine.multiCoreEnabled = false;
                engine.sleepWhenSilent = sl == 0;
                for (int t = 0; t < 4; ++t)
                {
                    auto* tr = engine.addTrack ("T" + String (t), Colours::white);
                    tr->inRoute = { "", 0, true };
                    engine.applyRouting (*tr, nullptr, nullptr, true, false);
                    String err;
                    for (int j = 0; j < 10; ++j) engine.addPlugin (*tr, AuditionFx::describe (AuditionFx::infos()[6]), err);
                    if (auto* e = engine.addPlugin (*tr, AuditionFx::describe (AuditionFx::infos()[1]), err))
                    { setParam (*e->instance, "b1On", 1.0f); setParam (*e->instance, "b1Gain", 3.0f); }
                }
                AudioBuffer<float> in (2, 256), o (2, 256);
                Random rnd (9);
                int64 k = 0;
                for (int bl = 0; bl < 48000 * 6 / 256; ++bl)
                {
                    const bool silent = bl >= 187 && bl < 937;
                    for (int i = 0; i < 256; ++i, ++k)
                    {
                        const float x = silent ? 0.0f : signalAt (k, rnd);
                        in.setSample (0, i, x); in.setSample (1, i, x);
                    }
                    const auto t0 = Time::getHighResolutionTicks();
                    engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, o.getArrayOfWritePointers(), 2, 256, {});
                    if (silent) silentSecs[sl] += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                    if (sl == 0 && bl == 930) for (auto& t : engine.getTracks()) asleepSeen += t->asleep.load() ? 1 : 0;
                    if (sl == 0 && bl == 937) firstAfter = o.getMagnitude (0, 0, 256);
                    for (int i = 0; i < 256; ++i) out[sl].push_back (o.getSample (0, i));
                }
            }
            float diff = 0, peak = 0;
            for (size_t i = 0; i < out[0].size(); ++i) { diff = jmax (diff, std::abs (out[0][i] - out[1][i])); peak = jmax (peak, std::abs (out[1][i])); }
            log << "Tracce in pausa nel silenzio (4 tracce con 10 multibanda, 4 s): CPU " << String (silentSecs[1] / 4.0 * 100.0, 2) << "% -> " << String (silentSecs[0] / 4.0 * 100.0, 2)
                << "%, tracce in pausa " << asleepSeen << "/4, primo blocco col segnale di ritorno: picco " << String (firstAfter, 3)
                << ", differenza massima in uscita " << String (Decibels::gainToDecibels (diff / jmax (1.0e-9f, peak), -200.0f), 1) << " dB rispetto al picco\n";
        }
        return log;
    }

    /** 6 tracce con riduzione rumore DeepFilterNet: un core contro piu' core. L'uscita deve essere identica. */
    inline String multiCoreTest (bool deepFilter = true)
    {
        String log;
        std::vector<float> outs[2];
        double secs[2] {}, worst[2] {};
        int parallel[2] {}, overloadCount[2] {};
        for (int mc = 0; mc < 2; ++mc)
        {
            AudioPluginFormatManager fm;
            AudioEngine engine (fm);
            engine.prepareForTest (48000.0, 256, 2, 2);
            engine.multiCoreEnabled = mc == 1;
            for (int k = 0; k < 6; ++k)
            {
                auto* t = engine.addTrack ("T" + String (k), Colours::white);
                t->inRoute = { "", 0, true };
                engine.applyRouting (*t, nullptr, nullptr, true, false);
                String err;
                if (deepFilter)
                {
                    auto* s = engine.addPlugin (*t, AuditionFx::describe (AuditionFx::infos()[8]), err);
                    if (s != nullptr) setParam (*s->instance, "intensity", (float) (k % 5));
                }
                else
                    for (int j = 0; j < 40; ++j) engine.addPlugin (*t, AuditionFx::describe (AuditionFx::infos()[6]), err);
                auto* e = engine.addPlugin (*t, AuditionFx::describe (AuditionFx::infos()[1]), err);
                if (e != nullptr) { setParam (*e->instance, "b1On", 1.0f); setParam (*e->instance, "b1Gain", (float) k); }
            }
            AudioBuffer<float> in (2, 256), out (2, 256);
            Random rnd (7);
            const int blocks = 48000 * 5 / 256;
            for (int bl = 0; bl < blocks; ++bl)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float x = (rnd.nextFloat() - 0.5f) * 0.1f + 0.2f * (float) std::sin ((bl * 256 + i) * 0.03);
                    in.setSample (0, i, x); in.setSample (1, i, x * 0.7f);
                }
                const auto t0 = Time::getHighResolutionTicks();
                engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, 256, {});
                const double s = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                secs[mc] += s;
                if (bl > 50) worst[mc] = jmax (worst[mc], s);
                if (engine.parallelBlocks.load() > 0) ++parallel[mc];
                for (int i = 0; i < 256; ++i) outs[mc].push_back (out.getSample (0, i));
            }
            if (mc == 1) log << "Thread di supporto: " << engine.numWorkerThreads() << "\n";
            overloadCount[mc] = engine.overloads.load();
        }
        float maxDiff = 0;
        for (size_t i = 0; i < outs[0].size(); ++i) maxDiff = jmax (maxDiff, std::abs (outs[0][i] - outs[1][i]));
        const double blockMs = 256.0 / 48.0;
        for (int mc = 0; mc < 2; ++mc)
            log << (mc == 0 ? "Un core:   " : "Piu' core: ") << "CPU media " << String (secs[mc] / 5.0 * 100.0, 1) << "% del tempo reale"
                << ", blocco peggiore " << String (worst[mc] * 1000.0, 2) << " ms su " << String (blockMs, 2) << " ms"
                << ", blocchi in parallelo " << parallel[mc] << ", blocchi troppo lenti (rilevati) " << overloadCount[mc] << "\n";
        log << "Differenza tra le due uscite: " << String (maxDiff, 8) << " (ideale 0)\n";
        return log;
    }

    /** Percentuale di un core per elaborare 10 s di audio a 48 kHz. */
    inline double cpu (AudioProcessor& p, int bs)
    {
        AudioBuffer<float> b (2, bs); MidiBuffer midi; Random rnd (1);
        const int blocks = 48000 * 10 / bs;
        double secs = 0;
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < bs; ++i) b.setSample (c, i, (rnd.nextFloat() - 0.5f) * 0.5f);
            const auto t0 = Time::getHighResolutionTicks();
            p.processBlock (b, midi);
            secs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
        }
        return secs / 10.0 * 100.0;
    }

    inline String cpuTests()
    {
        String log;
        for (int bs : { 64, 256 })
        {
            auto eq = makeFx (1, bs);
            setParam (*eq, "hpOn", 1.0f); setParam (*eq, "lpOn", 1.0f); setParam (*eq, "lsGain", 3.0f); setParam (*eq, "hsGain", -2.0f);
            for (int b = 1; b <= 5; ++b) { setParam (*eq, "b" + String (b) + "On", 1.0f); setParam (*eq, "b" + String (b) + "Gain", 2.0f); }
            log << "  EQ parametrico (15 filtri), buffer " << bs << ": " << String (cpu (*eq, bs), 3) << " %\n";

            for (int fxIndex : { 0, 2, 3, 5, 6, 7 })
            {
                auto fx = makeFx (fxIndex, bs);
                if (fxIndex == 0) { setParam (*fx, "compOn", 1.0f); setParam (*fx, "gateOn", 1.0f); setParam (*fx, "expOn", 1.0f); setParam (*fx, "limOn", 1.0f); }
                if (fxIndex == 3) setParam (*fx, "truePeak", 1.0f);
                log << "  " << fx->getName() << ", buffer " << bs << ": " << String (cpu (*fx, bs), 3) << " %\n";
            }

            auto apo = makeFx (4, bs);
            if (auto* a = dynamic_cast<AuditionFx::ApoEQ*> (apo.get()))
                a->setConfig ("Preamp: -4 dB\nGraphicEQ: 20 -3; 60 2; 200 -1; 1000 0; 3000 3; 8000 -2; 16000 1\nFilter: ON PK Fc 2500 Hz Gain 2 dB Q 1.4\n");
            { AudioBuffer<float> w (2, bs); MidiBuffer m; for (int i = 0; i < 200; ++i) { apo->processBlock (w, m); Thread::sleep (2); } }   // attende il caricamento dell'IR
            log << "  Equalizer APO (GraphicEQ, FIR 4096), buffer " << bs << ": " << String (cpu (*apo, bs), 3) << " %\n";

            AudioPluginFormatManager fm;
            AudioEngine engine (fm);
            engine.prepareForTest (48000.0, bs, 2, 2);
            for (int t = 0; t < 16; ++t)
            {
                auto* tr = engine.addTrack ("T" + String (t), Colours::white);
                tr->inRoute = { "", 0, true };
                engine.applyRouting (*tr, nullptr, nullptr, true, false);
            }
            AudioBuffer<float> in (2, bs), out (2, bs);
            in.clear();
            const int blocks = 48000 * 10 / bs;
            const auto t0 = Time::getHighResolutionTicks();
            for (int k = 0; k < blocks; ++k)
                engine.audioDeviceIOCallbackWithContext (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 2, bs, {});
            const double pct = Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / 10.0 * 100.0;
            log << "  Motore, 16 tracce senza plugin, buffer " << bs << ": " << String (pct, 3) << " %\n";
        }
        return log;
    }

    inline String run()
    {
        if (SystemStats::getEnvironmentVariable ("BQ_DSP_ONLY", {}) == "glitch") return "== Voce a scatti ==\n" + GlitchSelfTest::run();
        if (SystemStats::getEnvironmentVariable ("BQ_DSP_ONLY", {}) == "rete") return "== Rete della voce ==\n" + voiceNetRowsTest();
        String log;
        // avanzamento scritto subito accanto all'exe: se un test fa chiudere il programma si vede dove
        const File progress = File::getSpecialLocation (File::currentExecutableFile).getSiblingFile ("dsp-avanzamento.txt");
        progress.replaceWithText ({});
        auto mark = [&] (const String& s) { progress.appendText (s + "\n"); };
        log << "== Deriva cavo virtuale ==\n";
        for (double ppm : { 150.0, -150.0 })
            for (bool dir : { true, false })
                log << driftTest (ppm, dir);
        log << "con uno stallo di 300 ms al minuto 1:\n";
        for (bool dir : { true, false })
            log << "  " << driftTest (150.0, dir, 300.0, 60.0);
        mark ("Click EQ");
        log << "\n== Click EQ ==\n" << eqClickTest();
        mark ("Mute");
        log << "\n== Mute ==\n" << muteTailTest();
        mark ("Cambio preset");
        log << "\n== Cambio preset ==\n" << crossfadeTest();
        mark ("Protezione crash plugin");
        log << "\n== Protezione crash plugin ==\n" << crashGuardTest();
        mark ("Effetti integrati");
        log << "\n== Effetti integrati ==\n" << builtinTests();
        mark ("Piu' core (6 tracce con DeepFilterNet + EQ)");
        log << "\n== Piu' core (6 tracce con DeepFilterNet + EQ) ==\n" << multiCoreTest();
        mark ("Piu' core (6 tracce con 40 compressori multibanda)");
        log << "\n== Piu' core (6 tracce con 40 compressori multibanda) ==\n" << multiCoreTest (false);
        mark ("Silenzio");
        log << "\n== Silenzio ==\n" << silenceTest();
        mark ("Mono automatico");
        log << "\n== Mono automatico ==\n" << autoMonoTest();
        mark ("Cambi rapidi");
        log << switchTest();
        mark ("Voce profonda");
        log << "\n== Voce profonda ==\n" << voiceDeepenerTest();
        mark ("EQ, compressore, de-esser, riduzione rumore");
        log << "\n== EQ, compressore, de-esser, riduzione rumore ==\n" << coreEffectsTest();
        mark ("Autotune");
        log << "\n== Autotune ==\n" << pitchCorrectorTest();
        mark ("Restauro voce");
        log << "\n== Rete della voce ==\n" << voiceNetRowsTest() << "\n== Restauro voce ==\n" << voiceRestoreTest() << "\n== Togli riverbero ==\n" << dereverbTest();
        mark ("Voce a scatti");
        log << "\n== Voce a scatti ==\n" << GlitchSelfTest::run();
        mark ("Creazione");
        log << "\n== Creazione ==\n" << nrCreationTest();
        mark ("CPU (percentuale di un core)");
        log << "\n== CPU (percentuale di un core) ==\n" << cpuTests();
        mark ("De-esser a riposo");
        {
            // de-esser: CPU con una voce senza sibilanti (a riposo) e con "s" continue (sempre in azione)
            for (int what = 0; what < 2; ++what)
            {
                auto d = makeFx (7, 256);
                AudioBuffer<float> b (2, 256); MidiBuffer m; Random rnd (4); int64 k = 0; double secs = 0;
                AuditionFx::StereoBiquad hp; hp.c = AuditionFx::Biquad::pass2 (48000.0, 6000.0, 0.7071, true);
                const int blocks = 48000 * 5 / 256;
                for (int bl = 0; bl < blocks; ++bl)
                {
                    for (int i = 0; i < 256; ++i, ++k)
                    {
                        const float x = what == 0 ? 0.2f * (float) std::sin (k * 0.02) : 0.3f * hp.process (rnd.nextFloat() * 2.0f - 1.0f, 0);
                        b.setSample (0, i, x); b.setSample (1, i, x);
                    }
                    const auto t0 = Time::getHighResolutionTicks();
                    d->processBlock (b, m);
                    secs += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                }
                log << "  De-esser " << (what == 0 ? "a riposo (voce senza sibilanti)" : "in azione (\"s\" continue)") << ", buffer 256: " << String (secs / 5.0 * 100.0, 3) << " %\n";
            }
        }
        return log;
    }
}
