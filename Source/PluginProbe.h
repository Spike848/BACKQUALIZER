#pragma once
#include <JuceHeader.h>
#include "AudioEngine.h"

/** Analisi "a scatola chiusa" di un plugin della sessione: cosa fa al suono.
    Uso: BACKQUALIZER.exe --test-plugin "sessione.bmlive" "parte del nome" "risultato.txt"
    Niente scheda audio: il plugin viene caricato con lo stato salvato e gli si danno segnali di prova. */
namespace PluginProbe
{
    using namespace juce;
    using Vec = std::vector<float>;

    struct Probe
    {
        AudioPluginInstance& p;
        double sr = 48000.0;
        int bs = 256;
        Vec lastR;
        double cpuSec = 0, audioSec = 0;

        /** Mezzo secondo di silenzio per svuotare, poi il segnale (uguale su tutti i canali d'ingresso). */
        Vec run (const Vec& in)
        {
            const int nch = jmax (2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
            AudioBuffer<float> b (nch, bs);
            MidiBuffer m;
            Vec outL, outR;
            const int pre = (int) sr;
            const int total = pre + (int) in.size();
            for (int pos = 0; pos < total; pos += bs)
            {
                b.clear();
                for (int i = 0; i < bs; ++i)
                {
                    const int k = pos + i - pre;
                    const float x = (k >= 0 && k < (int) in.size()) ? in[(size_t) k] : 0.0f;
                    for (int c = 0; c < jmin (2, p.getTotalNumInputChannels()); ++c) b.setSample (c, i, x);
                }
                const auto t0 = Time::getHighResolutionTicks();
                p.processBlock (b, m);
                cpuSec += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
                audioSec += bs / sr;
                for (int i = 0; i < bs; ++i)
                    if (pos + i >= pre)
                    {
                        outL.push_back (b.getSample (0, i));
                        outR.push_back (b.getSample (jmin (1, nch - 1), i));
                    }
            }
            outL.resize (in.size()); outR.resize (in.size());
            lastR = outR;
            return outL;
        }
    };

    inline double rms (const Vec& v, size_t from = 0, size_t to = 0)
    {
        if (to == 0 || to > v.size()) to = v.size();
        double s = 0; for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
        return std::sqrt (s / (double) jmax ((size_t) 1, to - from));
    }
    inline double db (double x) { return 20.0 * std::log10 (jmax (1.0e-12, x)); }

    /** Spettro di potenza medio (Welch, Hann, FFT 2^order, 50%). */
    inline std::vector<double> powerSpectrum (const Vec& v, int order, size_t from = 0)
    {
        const int N = 1 << order;
        dsp::FFT fft (order);
        std::vector<double> acc ((size_t) N / 2 + 1, 0.0);
        std::vector<float> buf ((size_t) N * 2);
        int frames = 0;
        for (size_t s = from; s + (size_t) N <= v.size(); s += (size_t) N / 2, ++frames)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i)
                buf[(size_t) i] = v[s + (size_t) i] * (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int k = 0; k <= N / 2; ++k) acc[(size_t) k] += (double) buf[(size_t) k] * buf[(size_t) k];
        }
        for (auto& a : acc) a /= jmax (1, frames);
        return acc;
    }

    /** Ritardo tra ingresso e uscita (massimo della correlazione, fino a 400 ms). */
    inline int measureDelay (const Vec& in, const Vec& out, double sr)
    {
        const int maxLag = (int) (0.4 * sr);
        const size_t len = jmin ((size_t) (sr * 1.5), in.size() - (size_t) maxLag);
        int best = 0; double bestC = -1e30;
        for (int lag = 0; lag < maxLag; ++lag)
        {
            double c = 0;
            for (size_t i = 0; i < len; i += 2) c += (double) in[i] * out[i + (size_t) lag];
            if (c > bestC) { bestC = c; best = lag; }
        }
        return best;
    }

    /** Voce sintetica: armoniche di f0 con tre formanti (vocale "a"), leggera modulazione sillabica. */
    inline Vec voice (double sr, double secs, double f0, double rmsTarget, bool syllables = true)
    {
        const int n = (int) (sr * secs);
        Vec v ((size_t) n, 0.0f);
        const double F[3] = { 700, 1220, 2600 }, B[3] = { 110, 120, 160 }, G[3] = { 1.0, 0.6, 0.3 };
        Random r (5);
        for (int k = 1; k * f0 < 9000.0; ++k)
        {
            const double f = k * f0;
            double w = 0.03;
            for (int j = 0; j < 3; ++j) w += G[j] / (1.0 + std::pow ((f - F[j]) / B[j], 2.0));
            w /= std::sqrt ((double) k);
            const double ph = r.nextDouble() * 6.28318;
            const double dphi = MathConstants<double>::twoPi * f / sr;
            for (int i = 0; i < n; ++i) v[(size_t) i] += (float) (w * std::sin (ph + dphi * i));
        }
        for (int i = 0; i < n; ++i)
        {
            const double env = syllables ? 0.6 + 0.4 * std::sin (MathConstants<double>::twoPi * 3.0 * i / sr) : 1.0;
            v[(size_t) i] *= (float) env;
        }
        const double g = rmsTarget / jmax (1e-9, rms (v));
        for (auto& x : v) x = (float) (x * g);
        return v;
    }

    inline Vec noise (double sr, double secs, double rmsTarget, int seed = 1)
    {
        Random r (seed);
        Vec v ((size_t) (sr * secs));
        for (auto& x : v) x = (r.nextFloat() * 2.0f - 1.0f);
        const double g = rmsTarget / rms (v);
        for (auto& x : v) x = (float) (x * g);
        return v;
    }

    /** Frequenza fondamentale stimata (autocorrelazione, 50-500 Hz) su un tratto. */
    inline double pitchOf (const Vec& v, size_t from, size_t len, double sr)
    {
        const int minLag = (int) (sr / 500.0), maxLag = (int) (sr / 50.0);
        double e0 = 0; for (size_t i = 0; i < len; ++i) e0 += (double) v[from + i] * v[from + i];
        std::vector<double> c ((size_t) maxLag + 2, 0.0);
        for (int lag = minLag; lag <= maxLag + 1; ++lag)
        {
            double s = 0; for (size_t i = 0; i < len; ++i) s += (double) v[from + i] * v[from + i + (size_t) lag];
            c[(size_t) lag] = s / jmax (1e-12, e0);
        }
        // primo picco forte (evita di scambiare l'ottava sotto)
        double best = 0; int bl = 0;
        for (int lag = minLag + 1; lag <= maxLag; ++lag) best = jmax (best, c[(size_t) lag]);
        for (int lag = minLag + 1; lag <= maxLag; ++lag)
            if (c[(size_t) lag] > 0.85 * best && c[(size_t) lag] >= c[(size_t) lag - 1] && c[(size_t) lag] >= c[(size_t) lag + 1]) { bl = lag; break; }
        return bl > 0 ? sr / bl : 0.0;
    }

    inline const double* bandCentres() { static const double f[] = { 50, 80, 125, 200, 315, 500, 800, 1250, 2000, 3150, 5000, 8000, 12500 }; return f; }
    constexpr int numBands = 13;

    /** Livello (dB) per banda di terzo d'ottava allargata (+-1/3 ottava) da uno spettro di potenza. */
    inline std::vector<double> bandLevels (const std::vector<double>& P, int order, double sr)
    {
        const int N = 1 << order;
        std::vector<double> out;
        for (int b = 0; b < numBands; ++b)
        {
            const double fc = bandCentres()[b];
            const int k0 = (int) (fc * std::pow (2.0, -1.0 / 3.0) * N / sr), k1 = (int) (fc * std::pow (2.0, 1.0 / 3.0) * N / sr);
            double s = 0; for (int k = jmax (1, k0); k <= k1; ++k) s += P[(size_t) k];
            out.push_back (10.0 * std::log10 (jmax (1e-30, s)));
        }
        return out;
    }

    /** Picchi dello spettro sotto fmax (fino a 14), relativi al piu' forte. */
    inline String peaks (const Vec& v, size_t from, double sr, double fmax)
    {
        const int order = 16, N = 1 << order;
        Vec seg (v.begin() + (long) from, v.begin() + (long) jmin (v.size(), from + (size_t) N));
        seg.resize ((size_t) N, 0.0f);
        auto P = powerSpectrum (seg, order);
        double mx = 0; const int kmax = (int) (fmax * N / sr);
        for (int k = 2; k < kmax; ++k) mx = jmax (mx, P[(size_t) k]);
        struct Pk { double f, d; };
        std::vector<Pk> pk;
        for (int k = 3; k < kmax; ++k)
            if (P[(size_t) k] > P[(size_t) k - 1] && P[(size_t) k] >= P[(size_t) k + 1] && P[(size_t) k] > mx * 1e-4)
                pk.push_back ({ k * sr / N, 10.0 * std::log10 (P[(size_t) k] / mx) });
        std::sort (pk.begin(), pk.end(), [] (auto& a, auto& b) { return a.d > b.d; });
        if (pk.size() > 14) pk.resize (14);
        std::sort (pk.begin(), pk.end(), [] (auto& a, auto& b) { return a.f < b.f; });
        String s;
        for (auto& q : pk) s << String (q.f, 1) << " Hz (" << String (q.d, 1) << ") ";
        return s;
    }

    inline String run (const File& project, const String& nameSub)
    {
        String out;
        auto xml = XmlDocument::parse (project);
        if (xml == nullptr) return "File non leggibile";
        AudioPluginFormatManager fm;
        addDefaultFormatsToManager (fm);
        AudioEngine engine { fm };
        engine.prepareForTest (48000.0, 256, 2, 2);
        auto* scratch = engine.addTrack ("analisi", Colours::white);

        PluginSlot* slot = nullptr;
        for (auto* tr : xml->getChildIterator())
            for (auto* s : tr->getChildWithTagNameIterator ("SLOT"))
            {
                auto* d = s->getChildByName ("PLUGIN");
                PluginDescription desc;
                if (slot != nullptr || d == nullptr || ! desc.loadFromXml (*d) || ! desc.name.containsIgnoreCase (nameSub)) continue;
                MemoryBlock state; state.fromBase64Encoding (s->getStringAttribute ("state"));
                String err;
                slot = engine.addPlugin (*scratch, desc, err, &state);
                out << "Plugin: " << desc.descriptiveName << " (" << desc.manufacturerName << ", " << desc.pluginFormatName << " " << desc.version
                    << ", categoria " << desc.category << ") traccia " << tr->getStringAttribute ("name") << (slot == nullptr ? "  ERRORE " + err : String()) << "\n";
            }
        if (slot == nullptr || slot->instance == nullptr) return out + "Plugin non trovato o non caricato\n";
        auto& p = *slot->instance;
        const double sr = 48000.0;
        p.setNonRealtime (false);
        p.prepareToPlay (sr, 256);
        out << "Canali: " << p.getTotalNumInputChannels() << " in, " << p.getTotalNumOutputChannels() << " out; latenza dichiarata "
            << p.getLatencySamples() << " campioni (" << String (p.getLatencySamples() / 48.0, 1) << " ms); coda " << String (p.getTailLengthSeconds(), 2) << " s\n";
        MemoryBlock st; p.getStateInformation (st);
        out << "Stato salvato: " << (int) st.getSize() << " byte\n\nParametri (valore della tua sessione):\n";
        auto& params = p.getParameters();
        int knob = -1;
        for (int i = 0; i < params.size(); ++i)
        {
            auto* q = params[i];
            const auto nm = q->getName (64);
            out << "  [" << i << "] " << nm << " = " << q->getCurrentValueAsText() << " " << q->getLabel() << " (normalizzato " << String (q->getValue(), 3)
                << ", passi " << q->getNumSteps() << ", predefinito " << String (q->getDefaultValue(), 3) << ")\n";
            if (knob < 0 && (nm.containsIgnoreCase ("process") || nm.containsIgnoreCase ("deep") || nm.containsIgnoreCase ("amount")
                             || nm.containsIgnoreCase ("depth") || nm.containsIgnoreCase ("strength"))) knob = i;
        }
        if (params.isEmpty()) out << "  (nessuno)\n";

        Probe pr { p };
        // 1) ritardo reale
        auto nz = noise (sr, 2.5, 0.05);
        auto nzOut = pr.run (nz);
        const int dly = measureDelay (nz, nzOut, sr);
        out << "\nRitardo misurato (rumore): " << dly << " campioni (" << String (dly / 48.0, 1) << " ms)\n";
        const int dv = [&] { auto v = voice (sr, 2.5, 140, 0.05); auto o = pr.run (v); return measureDelay (v, o, sr); }();
        out << "Ritardo misurato (voce): " << dv << " campioni (" << String (dv / 48.0, 1) << " ms)\n";

        // 2) risposta su rumore e su voce: livello per banda (uscita - ingresso)
        auto bandDiff = [&] (const Vec& in, const Vec& o, int d)
        {
            Vec oa (o.begin() + d, o.end()), ia (in.begin(), in.end() - d);
            const size_t from = (size_t) (0.5 * sr);
            auto Pi = powerSpectrum (ia, 13, from), Po = powerSpectrum (oa, 13, from);
            auto bi = bandLevels (Pi, 13, sr), bo = bandLevels (Po, 13, sr);
            String s;
            for (int b = 0; b < numBands; ++b) s << String (bandCentres()[b], 0) << ":" << (bo[b] - bi[b] >= 0 ? "+" : "") << String (bo[b] - bi[b], 1) << " ";
            return s;
        };
        out << "\nVariazione per banda (dB, uscita - ingresso):\n  rumore bianco -26 dBFS: " << bandDiff (nz, nzOut, dly) << "\n";
        auto vIn = voice (sr, 4.0, 140, 0.05);
        auto vOut = pr.run (vIn);
        out << "  voce 140 Hz -26 dBFS:   " << bandDiff (vIn, vOut, dv) << "\n";
        out << "  livello totale voce: " << String (db (rms (vOut, (size_t) sr)) - db (rms (vIn, (size_t) sr)), 1) << " dB; destra uguale a sinistra: "
            << (pr.lastR == vOut ? "si'" : "no (differenza " + String (db (rms ([&] { Vec d (vOut.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = vOut[i] - pr.lastR[i]; return d; }())) - db (rms (vOut)), 1) + " dB)") << "\n";

        // 3) intonazione e armoniche
        auto steady = voice (sr, 3.0, 140, 0.05, false);
        auto stOut = pr.run (steady);
        const size_t at = (size_t) (1.2 * sr);
        out << "\nIntonazione (voce fissa 140 Hz): ingresso " << String (pitchOf (steady, at, 4096, sr), 1) << " Hz, uscita "
            << String (pitchOf (stOut, at + (size_t) dv, 4096, sr), 1) << " Hz\n";
        out << "  picchi ingresso (Hz, dB): " << peaks (steady, at, sr, 1200) << "\n";
        out << "  picchi uscita   (Hz, dB): " << peaks (stOut, at + (size_t) dv, sr, 1200) << "\n";
        {
            Vec sine ((size_t) (sr * 3));
            for (size_t i = 0; i < sine.size(); ++i) sine[i] = 0.1f * (float) std::sin (MathConstants<double>::twoPi * 200.0 * (double) i / sr);
            auto so = pr.run (sine);
            out << "  sinusoide 200 Hz -20 dBFS, picchi in uscita: " << peaks (so, at, sr, 2000) << "\n";
        }

        // 4) dipendenza dal livello (compressione / espansione)
        out << "\nGuadagno della voce secondo il livello d'ingresso:";
        for (double lv : { -50.0, -38.0, -26.0, -14.0, -6.0 })
        {
            auto v = voice (sr, 2.5, 140, std::pow (10.0, lv / 20.0));
            auto o = pr.run (v);
            out << " " << String (lv, 0) << " dBFS -> " << (db (rms (o, (size_t) sr)) - lv >= 0 ? "+" : "") << String (db (rms (o, (size_t) sr)) - db (rms (v, (size_t) sr)), 1) << " dB;";
        }
        out << "\n";

        // 5) manopola principale
        if (knob >= 0)
        {
            auto* q = params[knob];
            const float orig = q->getValue();
            out << "\nManopola '" << q->getName (64) << "' (voce 140 Hz, -26 dBFS):\n";
            for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                q->setValueNotifyingHost (v);
                const int lat = p.getLatencySamples();
                auto o = pr.run (vIn);
                auto so = pr.run (steady);
                out << "  " << q->getCurrentValueAsText() << ": latenza " << lat << ", totale " << String (db (rms (o, (size_t) sr)) - db (rms (vIn, (size_t) sr)), 1)
                    << " dB, intonazione " << String (pitchOf (so, at + (size_t) dv, 4096, sr), 1) << " Hz; bande " << bandDiff (vIn, o, dv) << "\n";
            }
            q->setValueNotifyingHost (orig);
        }
        // 6) ritardo vero dall'attacco: silenzio, poi voce di colpo; primo campione sopra -30 dB del picco
        {
            auto onset = [&] (const Vec& v) { float mx = 0; for (auto x : v) mx = jmax (mx, std::abs (x));
                                               for (size_t i = 0; i < v.size(); ++i) if (std::abs (v[i]) > mx * 0.0316f) return (int) i; return -1; };
            Vec burst ((size_t) (sr * 2), 0.0f);
            auto vb = voice (sr, 1.0, 140, 0.05, false);
            std::copy (vb.begin(), vb.end(), burst.begin() + (long) (sr * 0.5));
            auto bo = pr.run (burst);
            out << "\nRitardo dall'attacco (voce che parte dal silenzio): " << String ((onset (bo) - onset (burst)) / 48.0, 1) << " ms\n";
        }
        // 7) modalita'
        for (int i = 0; i < params.size(); ++i)
            if (params[i]->getName (64).containsIgnoreCase ("mode"))
            {
                auto* q = params[i]; const float orig = q->getValue();
                out << "\nModalita':\n";
                for (float v : { 0.0f, 0.5f, 1.0f })
                {
                    q->setValueNotifyingHost (v);
                    auto o = pr.run (vIn); auto so = pr.run (steady);
                    out << "  " << q->getCurrentValueAsText() << ": latenza " << p.getLatencySamples() << ", totale "
                        << String (db (rms (o, (size_t) sr)) - db (rms (vIn, (size_t) sr)), 1) << " dB, intonazione " << String (pitchOf (so, at + (size_t) dv, 4096, sr), 1)
                        << " Hz; bande " << bandDiff (vIn, o, dv) << "\n";
                }
                q->setValueNotifyingHost (orig);
            }
        // 8) livello assoluto del contenuto nuovo (dove la voce d'ingresso non ha energia)
        {
            auto Po = powerSpectrum (stOut, 13, (size_t) sr), Pi = powerSpectrum (steady, 13, (size_t) sr);
            auto lo = bandLevels (Po, 13, sr), li = bandLevels (Pi, 13, sr);
            double tot = 0; for (auto x : Po) tot += x;
            out << "\nLivello per banda rispetto al totale dell'uscita (voce fissa): ";
            for (int b = 0; b < numBands; ++b) out << String (bandCentres()[b], 0) << ":" << String (lo[b] - 10.0 * std::log10 (tot), 0) << "(in " << String (li[b] - 10.0 * std::log10 (tot), 0) << ") ";
            out << "\n";
        }
        out << "\nCPU: " << String (pr.cpuSec / jmax (1e-9, pr.audioSec) * 100.0, 2) << "% di un core (blocchi da 256)\n";
        return out;
    }
}
