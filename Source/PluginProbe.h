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
        if (in.size() <= (size_t) maxLag || out.size() < in.size()) return 0;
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


    /** Frequenza del picco piu' forte (interpolazione parabolica), FFT 2^16. */
    inline double peakFreq (const Vec& v, size_t from, double sr, double fLo = 20, double fHi = 20000)
    {
        const int order = 16, N = 1 << order;
        Vec seg (v.begin() + (long) from, v.begin() + (long) jmin (v.size(), from + (size_t) N));
        seg.resize ((size_t) N, 0.0f);
        auto P = powerSpectrum (seg, order);
        int best = 2;
        for (int k = jmax (2, (int) (fLo * N / sr)); k < jmin (N / 2 - 1, (int) (fHi * N / sr)); ++k) if (P[(size_t) k] > P[(size_t) best]) best = k;
        const double a = std::log (P[(size_t) best - 1] + 1e-30), b = std::log (P[(size_t) best] + 1e-30), c = std::log (P[(size_t) best + 1] + 1e-30);
        return (best + 0.5 * (a - c) / (a - 2 * b + c)) * sr / N;
    }

    inline Vec sine (double sr, double secs, double f, double amp)
    {
        Vec v ((size_t) (sr * secs));
        for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (amp * std::sin (MathConstants<double>::twoPi * f * (double) i / sr));
        return v;
    }

    /** Misure fini per clonare il comportamento (righe facili da leggere a macchina). */
    inline String details (AudioPluginInstance& p, int procIdx, int modeIdx)
    {
        String out;
        const double sr = 48000.0;
        auto& params = p.getParameters();
        auto* proc = params[procIdx];
        auto* mode = modeIdx >= 0 ? params[modeIdx] : nullptr;
        const float pOrig = proc->getValue(), mOrig = mode != nullptr ? mode->getValue() : 0.0f;
        Probe pr { p };
        const size_t at = (size_t) (1.5 * sr);

        // intonazione: rapporto per ogni valore della manopola, a varie frequenze e livelli
        for (float m : { 0.0f, 1.0f })
        {
            if (mode != nullptr) mode->setValueNotifyingHost (m);
            for (int s = 0; s <= 10; ++s)
            {
                proc->setValueNotifyingHost (s / 10.0f);
                out << "PITCH mode " << m << " proc " << s * 10;
                for (double f : { 120.0, 200.0, 1000.0, 4000.0 })
                {
                    auto o = pr.run (sine (sr, 3.0, f, 0.1));
                    out << " " << f << ":" << String (peakFreq (o, at, sr) / f, 5);
                }
                out << "\n";
            }
        }
        proc->setValueNotifyingHost (0.5f);
        if (mode != nullptr) mode->setValueNotifyingHost (1.0f);
        out << "PITCHLEVEL";
        for (double a : { 0.003, 0.03, 0.3 }) { auto o = pr.run (sine (sr, 3.0, 200, a)); out << " amp" << a << ":" << String (peakFreq (o, at, sr) / 200.0, 5); }
        out << "\n";

        // formanti: voce a 100 Hz con formante stretta a 1000 Hz e 2500 Hz; picco dell'inviluppo sulle armoniche
        {
            const int n = (int) (sr * 3);
            Vec v ((size_t) n, 0.0f);
            for (int k = 1; k * 100 < 6000; ++k)
            {
                const double f = k * 100.0;
                const double w = 0.02 + 1.0 / (1.0 + std::pow ((f - 1000.0) / 60.0, 2.0)) + 0.5 / (1.0 + std::pow ((f - 2500.0) / 80.0, 2.0));
                for (int i = 0; i < n; ++i) v[(size_t) i] += (float) (0.02 * w * std::sin (MathConstants<double>::twoPi * f * i / sr + k));
            }
            for (float pv : { 0.0f, 0.5f, 1.0f })
            {
                proc->setValueNotifyingHost (pv);
                auto o = pr.run (v);
                // ampiezza di ogni armonica (frequenza = k * f0 di uscita)
                const double f0 = 100.0 * (pv == 0.0f ? 1.0 : peakFreq (o, at, sr, 80, 120) / 100.0);
                const int order = 16, N = 1 << order;
                Vec seg (o.begin() + (long) at, o.begin() + (long) at + N);
                auto P = powerSpectrum (seg, order);
                auto amp = [&] (double f) { const int k = (int) std::round (f * N / sr); double m = 0; for (int j = k - 3; j <= k + 3; ++j) m = jmax (m, P[(size_t) j]); return 10 * std::log10 (m + 1e-30); };
                out << "FORMANT proc " << pv * 100 << " f0 " << String (f0, 2) << " harm";
                for (int k = 6; k <= 30; ++k) out << " " << String (k * f0, 0) << ":" << String (amp (k * f0), 1);
                out << "\n";
            }
        }

        // curva in frequenza: rumore a due livelli, bande di 1/6 d'ottava
        for (float m : { 0.0f, 1.0f })
            for (float pv : { 0.25f, 0.5f, 0.75f, 1.0f })
                for (double lv : { -46.0, -26.0 })
                {
                    if (mode != nullptr) mode->setValueNotifyingHost (m);
                    proc->setValueNotifyingHost (pv);
                    auto nz = noise (sr, 5.0, std::pow (10.0, lv / 20.0), 7);
                    auto o = pr.run (nz);
                    auto Pi = powerSpectrum (nz, 14, at), Po = powerSpectrum (o, 14, at);
                    out << "EQ mode " << m << " proc " << pv * 100 << " level " << lv;
                    for (double f = 31.25; f < 20000; f *= std::pow (2.0, 1.0 / 6.0))
                    {
                        const int N = 1 << 14;
                        const int k0 = (int) (f * std::pow (2.0, -1.0 / 12.0) * N / sr), k1 = (int) (f * std::pow (2.0, 1.0 / 12.0) * N / sr);
                        double si = 0, so = 0; for (int k = jmax (1, k0); k <= jmax (k0, k1); ++k) { si += Pi[(size_t) k]; so += Po[(size_t) k]; }
                        out << " " << String (f, 0) << ":" << String (10 * std::log10 ((so + 1e-30) / (si + 1e-30)), 2);
                    }
                    out << "\n";
                }

        // curva statica dei livelli: voce, per modo e manopola
        for (float m : { 0.0f, 1.0f })
            for (float pv : { 0.25f, 0.5f, 1.0f })
            {
                if (mode != nullptr) mode->setValueNotifyingHost (m);
                proc->setValueNotifyingHost (pv);
                out << "DYN mode " << m << " proc " << pv * 100;
                for (double lv = -60; lv <= 0; lv += 6)
                {
                    auto v = voice (sr, 3.0, 140, std::pow (10.0, lv / 20.0), false);
                    auto o = pr.run (v);
                    out << " " << lv << ":" << String (db (rms (o, at)) - db (rms (v, at)), 2);
                }
                out << "\n";
            }

        // tempi: voce fissa che salta -40 -> -10 dBFS a 2 s e torna a -40 a 4 s; guadagno ogni 10 ms
        {
            if (mode != nullptr) mode->setValueNotifyingHost (1.0f);
            proc->setValueNotifyingHost (0.5f);
            auto v = voice (sr, 6.0, 140, 1.0, false);
            Vec env (v.size());
            for (size_t i = 0; i < v.size(); ++i) { const double t = i / sr; const double g = (t >= 2.0 && t < 4.0) ? 0.316 : 0.01; v[i] = (float) (v[i] * g * 0.05 / 1.0); env[i] = (float) g; }
            // normalizza: voce di partenza a rms 1 -> 0.05
            auto o = pr.run (v);
            const int lat = p.getLatencySamples();
            out << "TIME lat " << lat << " gain(dB) ogni 10 ms da 1.8 s:";
            for (double t = 1.8; t < 5.0; t += 0.01)
            {
                const size_t a = (size_t) (t * sr), w = (size_t) (0.01 * sr);
                if (a + (size_t) lat + w >= o.size()) break;
                double si = 0, so = 0;
                for (size_t i = 0; i < w; ++i) { si += (double) v[a + i] * v[a + i]; so += (double) o[a + i + (size_t) lat] * o[a + i + (size_t) lat]; }
                out << " " << String (10 * std::log10 ((so + 1e-30) / (si + 1e-30)), 1);
            }
            out << "\n";
        }
        proc->setValueNotifyingHost (pOrig);
        if (mode != nullptr) mode->setValueNotifyingHost (mOrig);
        return out;
    }


    /** Misure comuni per il confronto (stessi segnali per i due plugin). */
    struct Meas { double ratio = 0, offHarm = 0, offHarmVib = 0; std::vector<double> eq46, eq26, dyn, timeUp, timeDown; double latency = 0; };

    inline std::vector<double> thirdOct (const Vec& in, const Vec& o, size_t from, double sr)
    {
        auto Pi = powerSpectrum (in, 14, from), Po = powerSpectrum (o, 14, from);
        std::vector<double> r;
        const int N = 1 << 14;
        for (double f = 50; f < 17000; f *= std::pow (2.0, 1.0 / 3.0))
        {
            const int k0 = (int) (f * std::pow (2.0, -1.0 / 6.0) * N / sr), k1 = (int) (f * std::pow (2.0, 1.0 / 6.0) * N / sr);
            double si = 0, so = 0; for (int k = jmax (1, k0); k <= jmax (k0, k1); ++k) { si += Pi[(size_t) k]; so += Po[(size_t) k]; }
            r.push_back (10 * std::log10 ((so + 1e-30) / (si + 1e-30)));
        }
        return r;
    }

    inline Meas measure (AudioPluginInstance& p)
    {
        const double sr = 48000.0;
        Probe pr { p };
        Meas m;
        const size_t at = (size_t) (1.5 * sr);
        m.latency = p.getLatencySamples();
        m.ratio = peakFreq (pr.run (sine (sr, 3.0, 200, 0.1)), at, sr) / 200.0;
        // disturbi dello spostamento: energia fuori dalle armoniche (voce fissa 140 Hz), rispetto al totale
        {
            auto v = voice (sr, 3.0, 140, 0.05, false);
            auto o = pr.run (v);
            const int order = 16, N = 1 << order;
            Vec seg (o.begin() + (long) at, o.begin() + (long) at + N);
            auto P = powerSpectrum (seg, order);
            const double f0 = 140.0 * m.ratio;
            double on = 0, tot = 0;
            for (int k = (int) (60.0 * N / sr); k < (int) (8000.0 * N / sr); ++k)
            {
                const double f = k * sr / N, h = f / f0, dist = std::abs (h - std::round (h)) * f0;
                tot += P[(size_t) k]; if (dist < 4.0) on += P[(size_t) k];
            }
            m.offHarm = 10 * std::log10 ((tot - on) / tot + 1e-12);
        }
        // voce con vibrato (5 Hz, +-3%) e sillabe: energia che cambia tra blocchi da 20 ms rispetto all'ingresso? si misura
        // la "ruvidita'": differenza media tra spettri successivi (dB), uscita meno ingresso
        {
            const int n = (int) (sr * 4.0);
            Vec v ((size_t) n, 0.0f);
            double ph[64] {};
            for (int i = 0; i < n; ++i)
            {
                const double f0 = 140.0 * (1.0 + 0.03 * std::sin (MathConstants<double>::twoPi * 5.0 * i / sr));
                double s = 0;
                for (int k = 1; k < 60 && k * f0 < 9000; ++k)
                {
                    ph[k] += MathConstants<double>::twoPi * k * f0 / sr;
                    const double f = k * f0;
                    double w = 0.03; const double F[3] = { 700, 1220, 2600 }, B[3] = { 110, 120, 160 }, G[3] = { 1.0, 0.6, 0.3 };
                    for (int j = 0; j < 3; ++j) w += G[j] / (1.0 + std::pow ((f - F[j]) / B[j], 2.0));
                    s += w / std::sqrt ((double) k) * std::sin (ph[k]);
                }
                v[(size_t) i] = (float) (0.01 * s);
            }
            auto o = pr.run (v);
            auto rough = [&] (const Vec& x)
            {
                const int N = 1024; dsp::FFT f (10); std::vector<float> b ((size_t) N * 2); std::vector<double> prev (N / 2, 0.0);
                double acc = 0; int cnt = 0;
                for (size_t s = (size_t) sr; s + N < x.size(); s += 480)
                {
                    std::fill (b.begin(), b.end(), 0.0f);
                    for (int i = 0; i < N; ++i) b[(size_t) i] = x[s + (size_t) i] * (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
                    f.performFrequencyOnlyForwardTransform (b.data());
                    double d = 0; int nb = 0;
                    for (int k = 3; k < 300; ++k) { const double l = 20 * std::log10 (b[(size_t) k] + 1e-9); if (cnt > 0) { d += std::abs (l - prev[(size_t) k]); ++nb; } prev[(size_t) k] = l; }
                    if (cnt > 0) acc += d / nb;
                    ++cnt;
                }
                return acc / jmax (1, cnt - 1);
            };
            m.offHarmVib = rough (o) - rough (v);
        }
        for (double lv : { -46.0, -26.0 })
        {
            auto nz = noise (sr, 5.0, std::pow (10.0, lv / 20.0), 7);
            auto o = pr.run (nz);
            (lv < -30 ? m.eq46 : m.eq26) = thirdOct (nz, o, at, sr);
        }
        for (double lv = -102; lv <= 0; lv += 6)
        {
            auto v = voice (sr, 3.0, 140, std::pow (10.0, lv / 20.0), false);
            auto o = pr.run (v);
            m.dyn.push_back (db (rms (o, at)) - db (rms (v, at)));
        }
        // gradino -66 -> -36 dBFS a 2 s, ritorno a 4 s: guadagno (dB) a 0, 10, 20, 50, 100, 200, 400 ms dopo
        auto v = voice (sr, 6.0, 140, 1.0, false);
        for (size_t i = 0; i < v.size(); ++i) { const double t = i / sr; v[i] = (float) (v[i] * ((t >= 2.0 && t < 4.0) ? 0.316 : 0.01) * 0.05); }
        auto o = pr.run (v);
        const int lat = p.getLatencySamples();
        auto gainAt = [&] (double t)
        {
            const size_t a = (size_t) (t * sr), w = (size_t) (0.01 * sr);
            double si = 0, so = 0;
            for (size_t i = 0; i < w && a + i + (size_t) lat < o.size(); ++i) { si += (double) v[a + i] * v[a + i]; so += (double) o[a + i + (size_t) lat] * o[a + i + (size_t) lat]; }
            return 10 * std::log10 ((so + 1e-30) / (si + 1e-30));
        };
        for (double d : { 0.0, 0.01, 0.02, 0.05, 0.1, 0.2, 0.4 }) { m.timeUp.push_back (gainAt (2.02 + d)); m.timeDown.push_back (gainAt (4.02 + d)); }
        return m;
    }

    inline String fmtVec (const std::vector<double>& v, int dec = 1)
    {
        String s; for (auto x : v) s << (x >= 0 ? "+" : "") << String (x, dec) << " "; return s;
    }

    /** Confronto ERA (o altro) contro "Voce profonda" con impostazioni corrispondenti. */
    inline String compare (AudioPluginInstance& ref, int procIdx, int modeIdx)
    {
        String out;
        auto mine = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[9]));
        auto* vd = dynamic_cast<AuditionFx::VoiceDeepener*> (mine.get());
        mine->setRateAndBufferSizeDetails (48000.0, 256);
        auto& params = ref.getParameters();
        double totErr = 0; int totN = 0;
        for (int m : { 0, 1 })
            for (float a : { 0.25f, 0.46f, 0.75f, 1.0f })
            {
                params[procIdx]->setValueNotifyingHost (a);
                if (modeIdx >= 0) params[modeIdx]->setValueNotifyingHost ((float) m);
                AuditionFx::EffectBase::setReal (*vd->amount, a * 100.0f);
                vd->mode->setValueNotifyingHost ((float) m);
                mine->prepareToPlay (48000.0, 256);
                auto A = measure (ref), B = measure (*mine);
                auto diff = [] (const std::vector<double>& x, const std::vector<double>& y)
                { std::vector<double> d; for (size_t i = 0; i < x.size(); ++i) d.push_back (y[i] - x[i]); return d; };
                auto rmsOf = [] (const std::vector<double>& d) { double s = 0; for (auto x : d) s += x * x; return std::sqrt (s / jmax ((size_t) 1, d.size())); };
                const auto e46 = diff (A.eq46, B.eq46), e26 = diff (A.eq26, B.eq26), ed = diff (A.dyn, B.dyn);
                totErr += rmsOf (e46) + rmsOf (e26) + rmsOf (ed); totN += 3;
                out << "== modo " << m << " intensita' " << a * 100 << "% ==\n";
                out << "  fuori armoniche (dB): rif " << String (A.offHarm, 1) << " nostro " << String (B.offHarm, 1)
                    << "; ruvidita' col vibrato (dB in piu' dell'ingresso): rif " << String (A.offHarmVib, 2) << " nostro " << String (B.offHarmVib, 2) << "\n";
                out << "  intonazione: rif " << String (A.ratio, 5) << " nostro " << String (B.ratio, 5) << "; latenza rif " << A.latency << " nostro " << B.latency << "\n";
                out << "  EQ -46 (nostro - rif, terzi 50 Hz..16 kHz): " << fmtVec (e46) << " | rms " << String (rmsOf (e46), 2) << "\n";
                out << "  EQ -26: " << fmtVec (e26) << " | rms " << String (rmsOf (e26), 2) << "\n";
                out << "  livelli -102..0 rif:    " << fmtVec (A.dyn) << "\n  livelli -102..0 nostro: " << fmtVec (B.dyn) << " | rms diff " << String (rmsOf (ed), 2) << "\n";
                out << "  salita (0,10,20,50,100,200,400 ms) rif " << fmtVec (A.timeUp) << " nostro " << fmtVec (B.timeUp) << "\n";
                out << "  discesa rif " << fmtVec (A.timeDown) << " nostro " << fmtVec (B.timeDown) << "\n";
            }
        out << "\nERRORE MEDIO (rms dB): " << String (totErr / jmax (1, totN), 2) << "\n";
        return out;
    }


    /** Confronto su una registrazione vera: spettrogrammi in terzi d'ottava, livello nel tempo, ritardo effettivo. */
    inline bool sweepTiming = false;
    /** Modalita' "dinamica": parametri da cambiare prima della misura, "indice=valore normalizzato,..." */
    inline String overrides;
    inline double stepFreq = 300.0;   // "f=..." nelle sostituzioni
    inline bool stepOnly = false;     // "solo=1": solo i salti di livello
    inline bool burstOnly = false;    // "burst=1": rilascio dopo raffiche di durata diversa
    inline bool phaseOnly = false;    // "fase=1": fase del tono a riposo e compresso
    inline String compareFile (AudioPluginInstance& ref, int procIdx, int modeIdx, const File& wav, float amountPct, int modeSel)
    {
        String out;
        AudioFormatManager afm; afm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> rd (afm.createReaderFor (wav));
        if (rd == nullptr) return "File audio non leggibile: " + wav.getFileName() + "\n";
        const double sr = 48000.0;
        const int total = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 600));
        AudioBuffer<float> fb ((int) rd->numChannels, total);
        rd->read (&fb, 0, total, 0, true, true);
        // tratto di 30 s con piu' energia (passi di 5 s)
        const int seg = (int) (rd->sampleRate * 30);
        int bestStart = 0; double bestE = -1;
        for (int s = 0; s + seg <= total; s += (int) (rd->sampleRate * 5))
        {
            double e = 0; for (int c = 0; c < fb.getNumChannels(); ++c) e += fb.getRMSLevel (c, s, seg);
            if (e > bestE) { bestE = e; bestStart = s; }
        }
        Vec in ((size_t) jmin (seg, total));
        for (size_t i = 0; i < in.size(); ++i)
        {
            float v = 0; for (int c = 0; c < fb.getNumChannels(); ++c) v += fb.getSample (c, bestStart + (int) i);
            in[i] = v / (float) fb.getNumChannels();
        }
        // normalizza: parti attive a -26 dBFS rms
        { double s = 0; int n = 0; for (size_t i = 0; i + 480 < in.size(); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += in[i + k] * in[i + k]; e /= 480; if (e > 1e-6) { s += e; ++n; } }
          const double g = std::pow (10.0, -26.0 / 20.0) / std::sqrt (s / jmax (1, n) + 1e-20); for (auto& x : in) x = (float) (x * g); }
        out << "File: " << wav.getFileName() << " (" << String (rd->sampleRate, 0) << " Hz, " << (int) rd->numChannels << " canali), tratto da " << String (bestStart / rd->sampleRate, 0) << " s\n";

        auto mine = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[9]));
        auto* vd = dynamic_cast<AuditionFx::VoiceDeepener*> (mine.get());
        mine->setRateAndBufferSizeDetails (sr, 256);
        ref.getParameters()[procIdx]->setValueNotifyingHost (amountPct / 100.0f);
        if (modeIdx >= 0) ref.getParameters()[modeIdx]->setValueNotifyingHost ((float) modeSel);
        AuditionFx::EffectBase::setReal (*vd->amount, amountPct);
        vd->mode->setValueNotifyingHost ((float) modeSel);
        mine->prepareToPlay (sr, 256);
        Probe pa { ref }, pb { *mine };
        auto oa = pa.run (in), ob = pb.run (in);
        if (sweepTiming)
        {
            // stessa misura del livello nel tempo per vari tempi: quale segue meglio il riferimento
            auto lev = [&] (const Vec& v, int off) { std::vector<double> L; for (size_t s = (size_t) off; s + 480 < v.size(); s += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += v[s + k] * v[s + k]; L.push_back (10 * std::log10 (e / 480 + 1e-20)); } return L; };
            const int da = [&] { int best = 0; double bc = -1; for (int lag = 0; lag < 6000; lag += 24) { double c = 0; for (size_t i = 0; i + (size_t) lag < oa.size(); i += 16) c += std::abs (in[i]) * std::abs (oa[i + (size_t) lag]); if (c > bc) { bc = c; best = lag; } } return best; }();
            auto La = lev (oa, da), Li = lev (in, 0);
            double mx = -200; for (auto x : Li) mx = jmax (mx, x);
            String s;
            // riferimento interno: il nostro con giunte di base, per misurare quanto contano le sole giunte
            Vec base;
            {
                vd->envMs = 15; vd->atkMs = 30; vd->relMs = 18; vd->preDelayMs = 0; vd->jumpMinMs = 2.5; vd->jumpMaxMs = 12.5; vd->fadeMs = 3;
                mine->prepareToPlay (sr, 256); base = pb.run (in);
            }
            // ERA contro se stesso con le giunte in punti diversi (ingresso spostato di 37 ms)
            {
                const int sh = 37 * 48;
                Vec in2 ((size_t) sh, 0.0f); in2.insert (in2.end(), in.begin(), in.end());
                auto o2 = pa.run (in2);
                Vec o2s (o2.begin() + sh, o2.end());
                auto L2 = lev (o2s, da);
                double d = 0; int n = 0;
                for (size_t f = 0; f < jmin (La.size(), L2.size(), Li.size()); ++f) if (Li[f] > mx - 40) { d += std::abs (L2[f] - La[f]); ++n; }
                s << "BASE riferimento contro se stesso (giunte spostate): " << String (d / jmax (1, n), 3) << "\n";
            }
            const double envMs = 15.0, atkMs = 30.0, relMs = 18.0;
            for (double pre : { 0.0, 5.0 })
            for (auto jm : std::vector<std::array<double, 3>> { { 2.5, 12.5, 2 }, { 2.5, 12.5, 5 } })
                    {
                        vd->envMs = envMs; vd->atkMs = atkMs; vd->relMs = relMs; vd->preDelayMs = pre;
                        vd->jumpMinMs = jm[0]; vd->jumpMaxMs = jm[1]; vd->fadeMs = jm[2];
                        mine->prepareToPlay (sr, 256);
                        auto o = pb.run (in);
                        const int db_ = [&] { int best = 0; double bc = -1; for (int lag = 0; lag < 6000; lag += 8) { double c = 0; for (size_t i = 0; i + (size_t) lag < o.size(); i += 16) c += std::abs (in[i]) * std::abs (o[i + (size_t) lag]); if (c > bc) { bc = c; best = lag; } } return best; }();
                        auto Lb = lev (o, db_);
                        double d = 0; int n = 0;
                        for (size_t f = 0; f < jmin (La.size(), Lb.size(), Li.size()); ++f) if (Li[f] > mx - 40) { d += std::abs (Lb[f] - La[f]); ++n; }
                        // anche contro il nostro di base
                        auto Lbase = lev (base, db_);
                        double d2 = 0; int n2 = 0;
                        for (size_t f = 0; f < jmin (Lbase.size(), Lb.size(), Li.size()); ++f) if (Li[f] > mx - 40) { d2 += std::abs (Lb[f] - Lbase[f]); ++n2; }
                        s << "SPLICE anticipo " << pre << " salto " << jm[0] << "-" << jm[1] << " ms, sfumatura " << jm[2] << " ms: vs riferimento " << String (d / jmax (1, n), 3)
                          << ", vs nostro di base " << String (d2 / jmax (1, n2), 3) << ", latenza " << mine->getLatencySamples() / 48.0 << " ms\n";
                    }
            return out + s;
        }

        // inviluppi da 5 ms (in dB) e ritardo per correlazione degli inviluppi
        auto envOf = [] (const Vec& v) { std::vector<double> e; for (size_t i = 0; i + 240 <= v.size(); i += 240) { double s = 0; for (int k = 0; k < 240; ++k) s += v[i + k] * v[i + k]; e.push_back (std::sqrt (s / 240)); } return e; };
        auto ei = envOf (in), ea = envOf (oa), eb = envOf (ob);
        auto lagOf = [&] (const std::vector<double>& e)
        {
            int best = 0; double bc = -1;
            for (int lag = 0; lag < 40; ++lag) { double c = 0; for (size_t i = 0; i + (size_t) lag < e.size(); ++i) c += ei[i] * e[i + (size_t) lag]; if (c > bc) { bc = c; best = lag; } }
            // rifinitura al campione: correlazione sugli inviluppi da 1 ms attorno al migliore
            auto env1 = [] (const Vec& v) { std::vector<double> r; for (size_t i = 0; i + 48 <= v.size(); i += 48) { double s = 0; for (int k = 0; k < 48; ++k) s += v[i + k] * v[i + k]; r.push_back (std::sqrt (s / 48)); } return r; };
            return best * 240;
        };
        const int la = lagOf (ea), lb = lagOf (eb);
        // rifinitura fine con inviluppi da 1 ms
        auto fine = [&] (const Vec& o, int coarse)
        {
            std::vector<double> a, b;
            for (size_t i = 0; i + 48 <= in.size(); i += 48) { double s = 0; for (int k = 0; k < 48; ++k) s += in[i + k] * in[i + k]; a.push_back (std::sqrt (s)); }
            for (size_t i = 0; i + 48 <= o.size(); i += 48) { double s = 0; for (int k = 0; k < 48; ++k) s += o[i + k] * o[i + k]; b.push_back (std::sqrt (s)); }
            int best = coarse / 48; double bc = -1;
            for (int lag = jmax (0, coarse / 48 - 8); lag <= coarse / 48 + 8; ++lag) { double c = 0; for (size_t i = 0; i + (size_t) lag < b.size() && i < a.size(); ++i) c += a[i] * b[i + (size_t) lag]; if (c > bc) { bc = c; best = lag; } }
            return best * 48;
        };
        const int fa = fine (oa, la), fbb = fine (ob, lb);
        out << "Ritardo effettivo (dagli inviluppi): riferimento " << String (fa / 48.0, 1) << " ms (dichiarato " << String (ref.getLatencySamples() / 48.0, 1)
            << "), nostro " << String (fbb / 48.0, 1) << " ms (dichiarato " << String (mine->getLatencySamples() / 48.0, 1) << ")\n";

        // spettrogrammi allineati
        const int N = 2048, hop = 512; dsp::FFT fft (11);
        auto bandsOf = [&] (const Vec& v, int off, std::vector<std::vector<double>>& S, std::vector<double>& lev)
        {
            std::vector<float> b ((size_t) N * 2);
            for (size_t s = (size_t) off; s + N < v.size(); s += hop)
            {
                std::fill (b.begin(), b.end(), 0.0f);
                for (int i = 0; i < N; ++i) b[(size_t) i] = v[s + (size_t) i] * (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
                fft.performFrequencyOnlyForwardTransform (b.data());
                std::vector<double> row; double tot = 0;
                for (double f = 63; f < 16000; f *= std::pow (2.0, 1.0 / 3.0))
                {
                    const int k0 = (int) (f * std::pow (2.0, -1.0 / 6.0) * N / sr), k1 = (int) (f * std::pow (2.0, 1.0 / 6.0) * N / sr);
                    double e = 0; for (int k = jmax (1, k0); k <= jmax (k0, k1); ++k) e += (double) b[(size_t) k] * b[(size_t) k];
                    row.push_back (10 * std::log10 (e + 1e-20)); tot += e;
                }
                S.push_back (row); lev.push_back (10 * std::log10 (tot + 1e-20));
            }
        };
        std::vector<std::vector<double>> Si, Sa, Sb; std::vector<double> Li, La, Lb;
        bandsOf (in, 0, Si, Li); bandsOf (oa, fa, Sa, La); bandsOf (ob, fbb, Sb, Lb);
        const size_t nf = jmin (Si.size(), jmin (Sa.size(), Sb.size()));
        double maxL = -200; for (size_t f = 0; f < nf; ++f) maxL = jmax (maxL, Li[f]);
        double dAB = 0, dAI = 0, dLev = 0, dLevAI = 0; int cnt = 0, cntL = 0;
        std::vector<double> perBand (Si[0].size(), 0.0), pbLoud (Si[0].size(), 0.0), pbQuiet (Si[0].size(), 0.0), pbHf (Si[0].size(), 0.0);
        int nLoud = 0, nQuiet = 0, nHf = 0;
        std::vector<double> sortedL; for (size_t f = 0; f < nf; ++f) if (Li[f] >= maxL - 40) sortedL.push_back (Li[f]);
        std::sort (sortedL.begin(), sortedL.end());
        const double medL = sortedL.empty() ? 0 : sortedL[sortedL.size() / 2];
        for (size_t f = 0; f < nf; ++f)
        {
            if (Li[f] < maxL - 40) continue;   // solo dove c'e' segnale
            ++cntL; dLev += std::abs (Lb[f] - La[f]); dLevAI += std::abs (La[f] - Li[f]);
            {
                // frame "sibilante": piu' energia sopra 2 kHz che sotto 500 Hz
                double lo = 0, hi = 0; for (size_t k = 0; k < Si[f].size(); ++k) { const double e = std::pow (10.0, Si[f][k] / 10.0); if (k < 9) lo += e; if (k >= 15) hi += e; }
                const bool hf = hi > lo;
                for (size_t k = 0; k < Si[f].size(); ++k)
                {
                    const double d = Sb[f][k] - Sa[f][k];
                    if (hf) pbHf[k] += d; else if (Li[f] >= medL) pbLoud[k] += d; else pbQuiet[k] += d;
                }
                if (hf) ++nHf; else if (Li[f] >= medL) ++nLoud; else ++nQuiet;
            }
            for (size_t k = 0; k < Si[f].size(); ++k)
            {
                if (Sa[f][k] < maxL - 60) continue;
                dAB += std::abs (Sb[f][k] - Sa[f][k]); dAI += std::abs (Sa[f][k] - Si[f][k]); perBand[k] += Sb[f][k] - Sa[f][k]; ++cnt;
            }
        }
        out << "Differenza media nostro vs riferimento, per banda e fotogramma da 10 ms: " << String (dAB / jmax (1, cnt), 2) << " dB"
            << " (per confronto: riferimento vs voce originale " << String (dAI / jmax (1, cnt), 2) << " dB)\n";
        out << "Livello nel tempo: differenza media " << String (dLev / jmax (1, cntL), 2) << " dB (riferimento vs originale " << String (dLevAI / jmax (1, cntL), 2) << " dB)\n";
        out << "Scarto medio per banda (nostro - rif, 63 Hz..16 kHz): ";
        for (auto& x : perBand) out << String (x / jmax (1, cntL), 1) << " ";
        out << "\n  fotogrammi forti (" << nLoud << "): "; for (auto& x : pbLoud) out << String (x / jmax (1, nLoud), 1) << " ";
        out << "\n  fotogrammi deboli (" << nQuiet << "): "; for (auto& x : pbQuiet) out << String (x / jmax (1, nQuiet), 1) << " ";
        out << "\n  fotogrammi sibilanti (" << nHf << "): "; for (auto& x : pbHf) out << String (x / jmax (1, nHf), 1) << " ";
        out << "\n";
        return out;
    }


    /** Due toni: uno forte in basso, uno debole che cambia frequenza e livello. Guadagno del tono debole. */
    inline String bandProbe (AudioPluginInstance& p)
    {
        String out;
        const double sr = 48000.0;
        Probe pr { p };
        const double r = peakFreq (pr.run (sine (sr, 3.0, 200, 0.1)), (size_t) (1.5 * sr), sr) / 200.0;
        auto toneGain = [&] (const Vec& in, const Vec& o, double f)
        {
            const size_t at = (size_t) (1.5 * sr);
            const int order = 15, N = 1 << order;
            Vec a (in.begin() + (long) at, in.begin() + (long) at + N), b (o.begin() + (long) at, o.begin() + (long) at + N);
            auto Pi = powerSpectrum (a, order), Po = powerSpectrum (b, order);
            auto sumAround = [&] (const std::vector<double>& P, double ff) { const int k = (int) std::round (ff * N / sr); double s = 0; for (int j = k - 6; j <= k + 6; ++j) s += P[(size_t) j]; return s; };
            return 10 * std::log10 (sumAround (Po, f * r) / sumAround (Pi, f));
        };
        auto two = [&] (double fA, double lA, double fB, double lB)
        {
            Vec v ((size_t) (sr * 3.0));
            const double aA = std::sqrt (2.0) * std::pow (10.0, lA / 20.0), aB = std::sqrt (2.0) * std::pow (10.0, lB / 20.0);
            for (size_t i = 0; i < v.size(); ++i)
                v[i] = (float) (aA * std::sin (MathConstants<double>::twoPi * fA * i / sr) + aB * std::sin (MathConstants<double>::twoPi * fB * i / sr));
            return v;
        };
        out << "Rapporto " << String (r, 5) << "\n";
        out << "Tono debole (-60 dBFS) con tono forte a 300 Hz -20 dBFS: guadagno del debole secondo la frequenza\n ";
        for (double f : { 500.0, 800.0, 1200.0, 1800.0, 2500.0, 3500.0, 5000.0, 7000.0, 10000.0, 14000.0 })
        {
            auto v = two (300, -20, f, -60); auto o = pr.run (v);
            out << " " << f << ":" << String (toneGain (v, o, f), 1) << " (forte " << String (toneGain (v, o, 300), 1) << ")";
        }
        out << "\n\nGuadagno tono a 6 kHz secondo il suo livello (righe) e il livello del 300 Hz (colonne -60, -40, -20, -10):\n";
        for (double lB : { -80.0, -70.0, -60.0, -50.0, -40.0, -30.0, -20.0 })
        {
            out << "  6k " << lB << ":";
            for (double lA : { -60.0, -40.0, -20.0, -10.0 }) { auto v = two (300, lA, 6000, lB); auto o = pr.run (v); out << " " << String (toneGain (v, o, 6000), 1) << "/" << String (toneGain (v, o, 300), 1); }
            out << "\n";
        }
        out << "\nGuadagno tono a 1500 Hz secondo il suo livello (stesse colonne):\n";
        for (double lB : { -70.0, -50.0, -30.0, -20.0 })
        {
            out << "  1k5 " << lB << ":";
            for (double lA : { -60.0, -40.0, -20.0, -10.0 }) { auto v = two (300, lA, 1500, lB); auto o = pr.run (v); out << " " << String (toneGain (v, o, 1500), 1) << "/" << String (toneGain (v, o, 300), 1); }
            out << "\n";
        }
        out << "\nTono singolo, guadagno secondo frequenza e livello:\n";
        for (double f : { 150.0, 400.0, 1000.0, 3000.0, 8000.0 })
        {
            out << "  " << f << " Hz:";
            for (double l : { -70.0, -50.0, -30.0, -10.0 }) { auto v = sine (sr, 3.0, f, std::sqrt (2.0) * std::pow (10.0, l / 20.0)); auto o = pr.run (v); out << " " << l << ":" << String (toneGain (v, o, f), 1); }
            out << "\n";
        }
        return out;
    }


    /** Mappa per la stima: guadagni di toni singoli e di coppie, in tutte le impostazioni. Righe leggibili a macchina. */
    inline String gainMap (AudioPluginInstance& p, std::function<void (int, float)> set)
    {
        String out;
        const double sr = 48000.0;
        Probe pr { p };
        auto gainAt = [&] (const Vec& in, const Vec& o, double f, double r)
        {
            const size_t at = (size_t) (1.0 * sr);
            const int order = 15, N = 1 << order;
            Vec a (in.begin() + (long) at, in.begin() + (long) at + N), b (o.begin() + (long) at, o.begin() + (long) at + N);
            auto Pi = powerSpectrum (a, order), Po = powerSpectrum (b, order);
            auto sumAround = [&] (const std::vector<double>& P, double ff) { const int k = (int) std::round (ff * N / sr); double s = 0; for (int j = k - 6; j <= k + 6; ++j) s += P[(size_t) j]; return s; };
            return 10 * std::log10 (sumAround (Po, f * r) / sumAround (Pi, f));
        };
        auto tones = [&] (std::vector<std::pair<double, double>> t)
        {
            Vec v ((size_t) (sr * 1.8));
            for (auto& [f, l] : t) { const double a = std::sqrt (2.0) * std::pow (10.0, l / 20.0); for (size_t i = 0; i < v.size(); ++i) v[i] += (float) (a * std::sin (MathConstants<double>::twoPi * f * i / sr + f)); }
            return v;
        };
        for (int m : { 0, 1 })
            for (float a : { 0.25f, 0.5f, 0.75f, 1.0f })
            {
                set (m, a);
                const double r = std::pow (2.0, -a / 12.0);
                for (double f : { 100.0, 150.0, 250.0, 400.0, 650.0, 1000.0, 1600.0, 2500.0, 4000.0, 6300.0, 10000.0 })
                    for (double l : { -70.0, -50.0, -30.0, -10.0 })
                    {
                        auto v = tones ({ { f, l } }); auto o = pr.run (v);
                        out << "TONE " << m << " " << a << " " << f << " " << l << " " << String (gainAt (v, o, f, r), 2) << "\n";
                    }
                auto pair = [&] (double fs, double ls, double fw, double lw)
                {
                    auto v = tones ({ { fs, ls }, { fw, lw } }); auto o = pr.run (v);
                    out << "TWO " << m << " " << a << " " << fs << " " << ls << " " << fw << " " << lw << " " << String (gainAt (v, o, fw, r), 2) << " " << String (gainAt (v, o, fs, r), 2) << "\n";
                };
                for (double ls : { -40.0, -20.0 }) for (double fw : { 500.0, 800.0, 1200.0, 1800.0, 2500.0, 3500.0, 5000.0, 7000.0, 10000.0 }) pair (300, ls, fw, -60);
                for (double fw : { 100.0, 300.0, 1000.0, 3000.0 }) pair (6000, -20, fw, -60);
                for (double fw : { 300.0, 600.0, 3000.0, 6000.0 }) pair (1500, -20, fw, -60);
            }
        return out;
    }


    /** Risposta a un colpo isolato: inviluppo dell'uscita attorno al picco (2 ms per passo), in dB dal picco. */
    inline String clickShape (AudioPluginInstance& p)
    {
        const double sr = 48000.0;
        Probe pr { p };
        String out;
        for (int kind = 0; kind < 2; ++kind)
        {
            Vec v ((size_t) (sr * 2.0), 0.0f);
            const size_t t0 = (size_t) sr;
            if (kind == 0) v[t0] = 0.5f;   // impulso
            else for (int i = 0; i < 480; ++i) v[t0 + (size_t) i] = 0.3f * (float) std::sin (MathConstants<double>::twoPi * 1000.0 * i / sr) * (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / 480));   // 10 ms di 1 kHz
            auto o = pr.run (v);
            size_t pk = 0; for (size_t i = 0; i < o.size(); ++i) if (std::abs (o[i]) > std::abs (o[pk])) pk = i;
            double pe = 0; for (int k = -48; k < 48; ++k) pe = jmax (pe, (double) o[pk + (size_t) k] * o[pk + (size_t) k]);
            out << (kind == 0 ? "  impulso" : "  colpo 1 kHz 10 ms") << ", picco a " << String (((double) pk - (double) t0) / 48.0, 1) << " ms; da -60 a +80 ms (dB):";
            for (int ms = -60; ms <= 80; ms += 4)
            {
                double e = 0; const long a = (long) pk + (long) (ms * 48);
                for (int k = 0; k < 192; ++k) if (a + k >= 0 && a + k < (long) o.size()) e = jmax (e, (double) o[(size_t) (a + k)] * o[(size_t) (a + k)]);
                out << " " << String (10 * std::log10 (e / pe + 1e-12), 0);
            }
            out << "\n";
        }
        return out;
    }


    /** Ampiezza di una sinusoide di frequenza f nel tratto [from, from+len) (Goertzel). */
    inline double toneAmp (const Vec& v, size_t from, size_t len, double f, double sr)
    {
        const double w = MathConstants<double>::twoPi * f / sr;
        double re = 0, im = 0;
        for (size_t i = 0; i < len && from + i < v.size(); ++i)
        {
            const double x = v[from + i];
            re += x * std::cos (w * (double) (from + i));
            im += x * std::sin (w * (double) (from + i));
        }
        return 2.0 * std::sqrt (re * re + im * im) / (double) len;
    }

    inline std::complex<double> toneVec (const Vec& v, size_t from, size_t len, double f, double sr)
    {
        const double w = MathConstants<double>::twoPi * f / sr;
        std::complex<double> acc;
        for (size_t i = 0; i < len && from + i < v.size(); ++i)
            acc += (double) v[from + i] * std::polar (1.0, -w * (double) (from + i));
        return acc;
    }

    /** Compressori: ritardo reale, curva statica per frequenza e livello, risposta a salti di livello.
        Righe per la lettura a macchina: LAT, STATIC f livello guadagno, STEP nome t_ms guadagno. */
    inline String dynProbe (AudioPluginInstance& p)
    {
        String s;
        const double sr = 48000.0;
        Probe pr { p };
        auto nz = noise (sr, 2.0, 0.05);
        auto on = pr.run (nz);
        s << "LAT " << measureDelay (nz, on, sr) << "\n";
        const double freqs[] = { 60, 100, 130, 158, 200, 250, 316, 400, 500, 632, 800, 1000, 1500, 2500, 5000 };
        if (burstOnly)
        {
            const int d = measureDelay (nz, on, sr);
            for (double ms : { 2.0, 5.0, 10.0, 30.0, 100.0, 400.0 })
                for (double hi : { -10.0, -18.0 })
                {
                    const double fT = stepFreq, secA = 1.0, secB = ms / 1000.0;
                    Vec in ((size_t) ((secA + secB + 0.6) * sr)), env (in.size());
                    for (size_t i = 0; i < in.size(); ++i)
                    {
                        const double t = (double) i / sr;
                        env[i] = (float) std::pow (10.0, (t >= secA && t < secA + secB ? hi : -50.0) / 20.0);
                        in[i] = (float) (env[i] * std::sin (MathConstants<double>::twoPi * fT * t));
                    }
                    auto o = pr.run (in);
                    const int win = (int) std::round (sr / fT) * 2;
                    s << "BURST " << ms << " " << hi << " :";
                    for (double t : { 5.0, 10.0, 15.0, 20.0, 30.0, 40.0, 60.0, 80.0, 120.0, 200.0, 300.0 })
                    {
                        const double tt = secA + secB + t / 1000.0;
                        const size_t c = (size_t) (tt * sr) + (size_t) jmax (0, d), from = c - (size_t) win / 2;
                        s << " " << String (db (toneAmp (o, from, (size_t) win, fT, sr) / env[(size_t) (tt * sr)]), 3);
                    }
                    s << "\n";
                }
            return s;
        }
        if (phaseOnly)
        {
            for (double f : freqs)
                for (int L : { -60, -12, -6, 0 })
                {
                    auto in = sine (sr, 0.9, f, std::pow (10.0, L / 20.0));
                    auto o = pr.run (in);
                    const size_t from = (size_t) (0.5 * sr), len = (size_t) (0.4 * sr);
                    const auto h = toneVec (o, from, len, f, sr) / toneVec (in, from, len, f, sr);
                    s << "PHASE " << f << " " << L << " " << String (db (std::abs (h)), 3) << " " << String (std::arg (h) * 180.0 / MathConstants<double>::pi, 2) << "\n";
                }
            return s;
        }
        if (! stepOnly) for (double f : freqs)
        {
            for (int L = -72; L <= 0; L += 3)
            {
                const double amp = std::pow (10.0, L / 20.0);
                auto in = sine (sr, 0.9, f, amp);
                auto o = pr.run (in);
                const size_t from = (size_t) (0.5 * sr), len = (size_t) (0.4 * sr);
                const double g = toneAmp (o, from, len, f, sr) / jmax (1.0e-12, toneAmp (in, from, len, f, sr));
                s << "STATIC " << f << " " << L << " " << String (db (g), 3) << "\n";
            }
        }
        // salti di livello su un tono nella banda: guadagno istantaneo (demodulazione) ogni ms
        const double fT = stepFreq;
        const int d = measureDelay (nz, on, sr);
        struct StepDef { const char* name; double a, b; };
        for (auto st : { StepDef { "su-50-10", -50, -10 }, StepDef { "su-36-16", -36, -16 }, StepDef { "su-30-24", -30, -24 } })
        {
            const double secA = 1.0, secB = 0.8, secC = 1.2;
            Vec in ((size_t) ((secA + secB + secC) * sr));
            Vec env (in.size());
            for (size_t i = 0; i < in.size(); ++i)
            {
                const double t = (double) i / sr;
                const double lv = (t < secA || t >= secA + secB) ? st.a : st.b;
                env[i] = (float) std::pow (10.0, lv / 20.0);
                in[i] = (float) (env[i] * std::sin (MathConstants<double>::twoPi * fT * t));
            }
            auto o = pr.run (in);
            const int win = jmax (8, (int) std::round (sr / fT) * 2);   // due periodi
            auto gainAt = [&] (double tSec)
            {
                const size_t c = (size_t) (tSec * sr) + (size_t) jmax (0, d);
                if (c < (size_t) win || c + (size_t) win >= o.size()) return 0.0;
                const size_t from = c - (size_t) win / 2;
                const double a = toneAmp (o, from, (size_t) win, fT, sr);
                const double e = env[(size_t) (tSec * sr)];
                return db (a / e);
            };
            for (int q = -80; q <= 2800; q += (q < 200 ? 1 : 20)) s << "STEP " << st.name << " up " << (q * 0.25) << " " << String (gainAt (secA + q * 0.00025), 3) << "\n";
            for (int q = -80; q <= 4400; q += (q < 400 ? 1 : 20)) s << "STEP " << st.name << " down " << (q * 0.25) << " " << String (gainAt (secA + secB + q * 0.00025), 3) << "\n";
        }
        if (stepOnly) return s;
        // rilevatore: rumore rosa-ish in banda contro sinusoide di pari RMS (picco o RMS?)
        for (int L = -40; L <= -10; L += 6)
        {
            const double rmsT = std::pow (10.0, L / 20.0);
            auto sq = sine (sr, 0.9, fT, rmsT * std::sqrt (2.0));
            Vec sqw (sq.size());
            for (size_t i = 0; i < sq.size(); ++i) sqw[i] = (float) (sq[i] >= 0 ? rmsT : -rmsT);   // onda quadra stesso RMS
            auto o1 = pr.run (sq);
            const double g1 = toneAmp (o1, (size_t) (0.5 * sr), (size_t) (0.4 * sr), fT, sr) / toneAmp (sq, (size_t) (0.5 * sr), (size_t) (0.4 * sr), fT, sr);
            auto o2 = pr.run (sqw);
            const double g2 = toneAmp (o2, (size_t) (0.5 * sr), (size_t) (0.4 * sr), fT, sr) / toneAmp (sqw, (size_t) (0.5 * sr), (size_t) (0.4 * sr), fT, sr);
            s << "DETECT " << L << " sine " << String (db (g1), 3) << " square " << String (db (g2), 3) << "\n";
        }
        // due toni nella banda (picco = somma delle ampiezze, RMS piu' basso): picco o media?
        for (int L = -40; L <= -4; L += 3)
        {
            const double a = std::pow (10.0, L / 20.0) / 2.0;
            Vec in ((size_t) (0.9 * sr));
            for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (a * (std::sin (MathConstants<double>::twoPi * 300.0 * (double) i / sr) + std::sin (MathConstants<double>::twoPi * 370.0 * (double) i / sr)));
            auto o = pr.run (in);
            const size_t from = (size_t) (0.5 * sr), len = (size_t) (0.4 * sr);
            s << "DUO " << L << " " << String (db (toneAmp (o, from, len, 300.0, sr) / toneAmp (in, from, len, 300.0, sr)), 3)
              << " " << String (db (toneAmp (o, from, len, 370.0, sr) / toneAmp (in, from, len, 370.0, sr)), 3) << "\n";
        }
        // rumore nella banda a vari livelli (picco del rumore filtrato molto piu' alto della sua media)
        for (int L = -46; L <= -16; L += 3)
        {
            Vec in ((size_t) (1.2 * sr)); Random r (11);
            double lp1 = 0, lp2 = 0, hp = 0, prev = 0;
            for (auto& x : in)
            {
                const double w = r.nextFloat() * 2.0 - 1.0;
                lp1 += 0.06 * (w - lp1); lp2 += 0.06 * (lp1 - lp2);        // passa-basso ~ 500 Hz
                hp = 0.98 * (hp + lp2 - prev); prev = lp2;                    // passa-alto ~ 150 Hz
                x = (float) hp;
            }
            double e = 0; for (auto x : in) e += (double) x * x;
            const double gg = std::pow (10.0, L / 20.0) / std::sqrt (e / (double) in.size());
            for (auto& x : in) x = (float) (x * gg);
            auto o = pr.run (in);
            double eo = 0, ei = 0; for (size_t i = (size_t) (0.6 * sr); i + 2000 < in.size(); ++i) { ei += (double) in[i] * in[i]; }
            const int dd = measureDelay (nz, on, sr);
            for (size_t i = (size_t) (0.6 * sr); i + 2000 < in.size(); ++i) { const double v = o[i + (size_t) jmax (0, dd)]; eo += v * v; }
            s << "NOISE " << L << " " << String (10.0 * std::log10 (eo / ei), 3) << "\n";
        }
        return s;
    }

    /** Griglia della curva statica a 316 Hz (centro banda): per ogni combinazione di parametri, guadagno per livello. */
    inline String curveGrid (AudioPluginInstance& p, const Array<AudioProcessorParameter*>& params)
    {
        String s;
        const double sr = 48000.0, f = 316.0;
        Probe pr { p };
        const float knees[] = { 0.0f, 0.0625f, 0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f };          // 0 3 6 12 18 24 30 36 dB
        const float ranges[] = { 0.4875f, 0.475f, 0.45f, 0.425f, 0.4f, 0.35f, 0.3f, 0.2f, 0.1f, 0.0f };  // -0.75 -1.5 -3 -4.5 -6 -9 -12 -18 -24 -30
        const float ratios[] = { 0.1f, 0.2f, 0.3f, 0.45f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f };
        params[6]->setValueNotifyingHost (1.0f / 3.0f);   // soglia -40 dB: si arriva a 40 dB sopra soglia
        for (float rt : ratios) for (float kn : knees) for (float rg : ranges)
        {
            params[11]->setValueNotifyingHost (kn); params[7]->setValueNotifyingHost (rg); params[8]->setValueNotifyingHost (rt);
            s << "CURVE thr " << params[6]->getCurrentValueAsText() << " knee " << params[11]->getCurrentValueAsText() << " range " << params[7]->getCurrentValueAsText() << " ratio " << params[8]->getCurrentValueAsText() << " :";
            for (int L2 = -120; L2 <= 0; L2 += 3)
            {
                const double L = L2 * 0.5;
                const double amp = std::pow (10.0, L / 20.0);
                auto in = sine (sr, 0.6, f, amp);
                auto o = pr.run (in);
                const size_t from = (size_t) (0.35 * sr), len = (size_t) (0.2 * sr);
                s << " " << String (db (toneAmp (o, from, len, f, sr) / toneAmp (in, from, len, f, sr)), 3);
            }
            s << "\n";
        }
        return s;
    }

    /** Voce reale: il plug-in della sessione contro il nostro compressore di banda (impostazioni predefinite = quelle
        della sessione), a vari livelli d'ingresso. Uscite allineate con la latenza misurata di ciascuno. */
    /** "indice=valore,..." (valore normalizzato, o "@reale"). */
    inline void applyOverrides (AudioPluginInstance& p, const String& list)
    {
        auto& params = p.getParameters();
        for (auto& kv : StringArray::fromTokens (list, ",", ""))
        {
            const int i = kv.upToFirstOccurrenceOf ("=", false, false).trim().getIntValue();
            const auto val = kv.fromFirstOccurrenceOf ("=", false, false).trim();
            if (! isPositiveAndBelow (i, params.size()) || val.isEmpty()) continue;
            if (val.startsWithChar ('@')) { if (auto* rp = dynamic_cast<RangedAudioParameter*> (params[i])) rp->setValueNotifyingHost (rp->convertTo0to1 (val.substring (1).getFloatValue())); }
            else params[i]->setValueNotifyingHost (val.getFloatValue());
        }
    }


    /** Riduzione istantanea con voce a sinistra e tono debole (seno e poi coseno) a destra: con il collegamento
        stereo la destra esce come tono x guadagno istantaneo, senza voce. Scrive il guadagno (dB, a centro banda
        convertito in riduzione) ogni 12 campioni per il plugin e per il nostro. */
    inline String stereoGrTrace (AudioPluginInstance& ref, const File& wav, const File& outDir)
    {
        AudioFormatManager afm; afm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> rd (afm.createReaderFor (wav));
        if (rd == nullptr) return "File audio non leggibile\n";
        const double sr = 48000.0;
        const int total = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 60));
        AudioBuffer<float> fb ((int) rd->numChannels, total);
        rd->read (&fb, 0, total, 0, true, true);
        Vec base ((size_t) total);
        for (int i = 0; i < total; ++i) { float v = 0; for (int c = 0; c < fb.getNumChannels(); ++c) v += fb.getSample (c, i); base[(size_t) i] = v / (float) fb.getNumChannels(); }
        double act = 0; int na = 0;
        for (size_t i = 0; i + 480 < base.size(); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += base[i + k] * base[i + k]; e /= 480; if (e > 1e-6) { act += e; ++na; } }
        const double gl = std::pow (10.0, SystemStats::getEnvironmentVariable ("BQ_LEVEL", "-24").getDoubleValue() / 20.0) / std::sqrt (act / jmax (1, na) + 1e-20);
        for (auto& x : base) x = (float) (x * gl);
        if (SystemStats::getEnvironmentVariable ("BQ_SYNTH", "0") == "1")
        {
            // raffiche di tono a 300 Hz: picco a +3/+9/+15/+25 dB sopra -24,39 dBFS, durate 5/20/80/300 ms, pause di 1,5 s
            base.clear();
            const double thrPk = std::pow (10.0, -24.39 / 20.0);
            for (double ov : { 3.0, 9.0, 15.0, 25.0 })
                for (double durMs : { 5.0, 20.0, 80.0, 300.0 })
                {
                    base.insert (base.end(), (size_t) (0.3 * sr), 0.0f);
                    const int nb = (int) (durMs * 0.001 * sr);
                    const double a = thrPk * std::pow (10.0, ov / 20.0);
                    for (int k = 0; k < nb; ++k) base.push_back ((float) (a * std::sin (MathConstants<double>::twoPi * SystemStats::getEnvironmentVariable ("BQ_SYNTHF", "300").getDoubleValue() * k / sr)));
                    base.insert (base.end(), (size_t) (1.2 * sr), 0.0f);
                }
        }
        const double fT = SystemStats::getEnvironmentVariable ("BQ_TONEF", "316").getDoubleValue(), aT = std::pow (10.0, -50.0 / 20.0);
        const double w = MathConstants<double>::twoPi * fT / sr;
        const double f4 = std::pow (fT, 4.0), Hm = (f4 / (f4 + std::pow (158.03, 4.0))) * (std::pow (632.12, 4.0) / (f4 + std::pow (632.12, 4.0)));

        auto runStereo = [&] (AudioPluginInstance& p, bool cosTone, Vec& outR)
        {
            p.prepareToPlay (sr, 256);
            const int bs = 256, pre = (int) sr;
            AudioBuffer<float> b (2, bs); MidiBuffer m;
            const int n = pre + (int) base.size() + 4000;
            outR.assign ((size_t) n, 0.0f);
            for (int pos = 0; pos < n; pos += bs)
            {
                for (int i = 0; i < bs; ++i)
                {
                    const int k = pos + i - pre;
                    const bool in = k >= 0 && k < (int) base.size();
                    b.setSample (0, i, in ? base[(size_t) k] : 0.0f);
                    b.setSample (1, i, k >= -pre / 2 ? (float) (aT * (cosTone ? std::cos (w * k) : std::sin (w * k))) : 0.0f);
                }
                p.processBlock (b, m);
                for (int i = 0; i < bs && pos + i < n; ++i) outR[(size_t) (pos + i)] = b.getSample (1, i);
            }
            outR.erase (outR.begin(), outR.begin() + pre);
        };
        auto mine = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[10]));
        mine->setRateAndBufferSizeDetails (sr, 256);
        String s;
        std::vector<float> traces[2];
        for (int which = 0; which < 2; ++which)
        {
            auto& p = which == 0 ? ref : *mine;
            p.prepareToPlay (sr, 256);
            const int lat = p.getLatencySamples();
            Vec rs, rc;
            runStereo (p, false, rs); runStereo (p, true, rc);
            auto& tr = traces[which];
            for (size_t i = 0; i + (size_t) lat < rs.size() && i < base.size(); i += 12)
            {
                // y_s + j y_c = a * F * j e^{-jwk}... demodulazione esatta: (y_c + j y_s) * e^{-j w k}
                const double k = (double) i;
                const std::complex<double> z (rc[i + (size_t) lat], rs[i + (size_t) lat]);
                const auto gC = z * std::polar (1.0, -w * k) / aT;
                const double amp = std::abs (gC);
                const double g = 1.0 - (1.0 - amp) / Hm;
                tr.push_back ((float) (-20.0 * std::log10 (jmax (1.0e-6, g))));
            }
            s << (which == 0 ? "rif" : "nostro") << " latenza " << lat << "\n";
        }
        const size_t nn = jmin (traces[0].size(), traces[1].size());
        std::vector<float> both (nn * 2);
        for (size_t i = 0; i < nn; ++i) { both[2 * i] = traces[0][i]; both[2 * i + 1] = traces[1][i]; }
        outDir.getChildFile ("grs.f32").replaceWithData (both.data(), both.size() * sizeof (float));
        outDir.getChildFile ("x.f32").replaceWithData (base.data(), base.size() * sizeof (float));
        return s + "punti " + String ((int) nn) + "\n";
    }

    inline String compareDynFile (AudioPluginInstance& ref, const File& wav)
    {
        String s;

        AudioFormatManager afm; afm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> rd (afm.createReaderFor (wav));
        if (rd == nullptr) return "File audio non leggibile\n";
        const double sr = 48000.0;
        const int total = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 60));
        AudioBuffer<float> fb ((int) rd->numChannels, total);
        rd->read (&fb, 0, total, 0, true, true);
        Vec base ((size_t) total);
        for (int i = 0; i < total; ++i) { float v = 0; for (int c = 0; c < fb.getNumChannels(); ++c) v += fb.getSample (c, i); base[(size_t) i] = v / (float) fb.getNumChannels(); }
        double act = 0; int na = 0;
        for (size_t i = 0; i + 480 < base.size(); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += base[i + k] * base[i + k]; e /= 480; if (e > 1e-6) { act += e; ++na; } }
        const double baseRms = std::sqrt (act / jmax (1, na) + 1e-20);
        s << "File: " << wav.getFileName() << ", " << String (total / rd->sampleRate, 1) << " s\n";

        auto mine = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[10]));
        mine->setRateAndBufferSizeDetails (sr, 256);
        // BQ_SELF=1: riferimento = un'altra copia del nostro (per tarare quanto pesa una piccola differenza)
        std::unique_ptr<AudioPluginInstance> mine2;
        if (SystemStats::getEnvironmentVariable ("BQ_SELF", "0") == "1")
        {
            mine2 = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[10]));
            mine2->setRateAndBufferSizeDetails (sr, 256);
        }
        auto& refP = mine2 != nullptr ? *mine2 : ref;
        applyOverrides (refP, SystemStats::getEnvironmentVariable ("BQ_OVR", ""));
        applyOverrides (*mine, SystemStats::getEnvironmentVariable ("BQ_OVM", ""));
        mine->prepareToPlay (sr, 256);
        if (mine2 != nullptr) mine2->prepareToPlay (sr, 256);
        Probe pr { refP }, pm { *mine };
        // ritardi misurati sul rumore
        Vec nz (48000); { Random r (7); for (auto& x : nz) x = (r.nextFloat() * 2.0f - 1.0f) * 0.01f; }
        const int dR = measureDelay (nz, pr.run (nz), sr), dM = measureDelay (nz, pm.run (nz), sr);
        s << "Ritardo riferimento " << dR << ", nostro " << dM << " campioni\n";
        // tono fisso: differenza a regime e armoniche (ondulazione del guadagno dentro il periodo)
        for (double f : { 200.0, 300.0, 500.0 })
        {
            auto in = sine (sr, 1.0, f, std::pow (10.0, -10.0 / 20.0));
            auto oR = pr.run (in), oM = pm.run (in);
            const size_t from = (size_t) (0.5 * sr), len = (size_t) (0.4 * sr);
            double eRes = 0, eIn = 0;
            for (size_t i = from; i < from + len; ++i) { const double d = oR[i + (size_t) dR] - oM[i + (size_t) dM]; eRes += d * d; eIn += (double) in[i] * in[i]; }
            Vec aR (oR.begin() + dR, oR.end()), aM (oM.begin() + dM, oM.end());
            s << "TONO " << f << " Hz: differenza " << String (10.0 * std::log10 (eRes / eIn + 1e-30), 1) << " dB; armoniche rif/nostro (dB sotto il tono):";
            for (int h = 2; h <= 4; ++h)
                s << " " << h << "f " << String (db (toneAmp (aR, from, len, f * h, sr) / toneAmp (aR, from, len, f, sr)), 1) << "/" << String (db (toneAmp (aM, from, len, f * h, sr) / toneAmp (aM, from, len, f, sr)), 1);
            s << "\n";
        }
        for (double lv : { -30.0, -24.0, -18.0, -12.0 })
        {
            Vec in (base.size());
            const double g = std::pow (10.0, lv / 20.0) / baseRms;
            for (size_t i = 0; i < in.size(); ++i) in[i] = (float) (base[i] * g);
            auto oR = pr.run (in), oM = pm.run (in);
            double eIn = 0, eEffR = 0, eEffM = 0, eRes = 0, maxRes = 0;
            size_t n = 0;
            for (size_t i = 0; i + (size_t) jmax (dR, dM) < in.size(); ++i)
            {
                const double x = in[i], r = oR[i + (size_t) dR], m = oM[i + (size_t) dM];
                eIn += x * x; eEffR += (r - x) * (r - x); eEffM += (m - x) * (m - x); eRes += (r - m) * (r - m);
                maxRes = jmax (maxRes, std::abs (r - m)); ++n;
            }
            auto dbE = [n] (double e) { return 10.0 * std::log10 (e / jmax ((size_t) 1, n) + 1e-30); };
            if (lv == -24.0 && SystemStats::getEnvironmentVariable ("BQ_FRAMES", "0") == "1")
            {
                const int F = 240;
                for (size_t f0 = 0; f0 + F + (size_t) jmax (dR, dM) < in.size(); f0 += F)
                {
                    double a = 0, er = 0, em = 0, dot = 0, rs = 0;
                    for (size_t i = f0; i < f0 + F; ++i)
                    {
                        const double x = in[i], r = oR[i + (size_t) dR] - x, m = oM[i + (size_t) dM] - x;
                        a += x * x; er += r * r; em += m * m; dot += r * m; rs += (r - m) * (r - m);
                    }
                    s << "FR " << (int) (f0 / F) << " " << String (a, 9) << " " << String (er, 12) << " " << String (em, 12) << " " << String (dot, 12) << " " << String (rs, 12) << "\n";
                }
            }
            s << "VOCE livello " << lv << " dBFS: ingresso " << String (dbE (eIn), 1) << " dB, effetto rif " << String (dbE (eEffR), 1)
              << " nostro " << String (dbE (eEffM), 1) << " dB, differenza " << String (dbE (eRes), 1) << " dB (" << String (dbE (eRes) - dbE (eIn), 1)
              << " dB sotto il segnale, " << String (dbE (eRes) - dbE (eEffR), 1) << " dB sotto l'effetto), picco differenza " << String (db (maxRes), 1) << " dBFS\n";
        }
        return s;
    }


    /** Intonazione fuori linea (YIN a 12 kHz con rifinitura a piena frequenza): un valore in Hz ogni "hop" campioni, 0 = nessuna. */
    inline std::vector<float> lastAperiodicity;   // per ogni valore di f0Track: minimo della differenza normalizzata (0 = periodico)
    inline std::vector<float> f0Track (const Vec& x, double sr, int hop)
    {
        lastAperiodicity.clear();
        const int dec = 4;
        Vec d (x.size() / dec + 1, 0.0f);
        double a = 0, b = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            a += (x[i] - a) * 0.35; b += (a - b) * 0.35;   // passa-basso semplice prima della decimazione
            if (i % dec == 0) d[i / dec] = (float) b;
        }
        const double fs = sr / dec;
        const int tMax = (int) (fs / 50.0), tMin = (int) (fs / 1200.0), W = (int) (fs * 0.001 * SystemStats::getEnvironmentVariable ("BQ_F0W", "25").getDoubleValue());
        std::vector<float> out;
        std::vector<double> df ((size_t) tMax + 2);
        for (size_t pos = 0; pos + (size_t) hop <= x.size(); pos += (size_t) hop)
        {
            const int64 c = (int64) pos / dec - (W + tMax) / 2;
            if (c < 0 || c + W + tMax >= (int64) d.size()) { out.push_back (0.0f); continue; }
            double e = 0; for (int j = 0; j < W; ++j) e += (double) d[(size_t) (c + j)] * d[(size_t) (c + j)];
            if (e / W < 1.0e-7) { out.push_back (0.0f); continue; }
            double run = 0; df[0] = 1;
            for (int t = 1; t <= tMax; ++t)
            {
                double s = 0;
                for (int j = 0; j < W; ++j) { const double q = (double) d[(size_t) (c + j)] - d[(size_t) (c + j + t)]; s += q * q; }
                run += s; df[(size_t) t] = run > 0 ? s * t / run : 1;
            }
            { double mn = 1; for (int t = tMin; t <= tMax; ++t) mn = jmin (mn, df[(size_t) t]); lastAperiodicity.resize (out.size(), 1.0f); lastAperiodicity.push_back ((float) mn); }
            int f = -1;
            for (int t = tMin; t <= tMax; ++t)
                if (df[(size_t) t] < 0.15) { while (t + 1 <= tMax && df[(size_t) t + 1] < df[(size_t) t]) ++t; f = t; break; }
            if (f < 0) { out.push_back (0.0f); continue; }
            double tf = f;
            if (f > 1 && f < tMax) { const double p = df[(size_t) f - 1], q = df[(size_t) f], r = df[(size_t) f + 1], den = p - 2 * q + r; if (den > 1e-12) tf += jlimit (-0.5, 0.5, 0.5 * (p - r) / den); }
            // rifinitura a piena frequenza
            const int L0 = (int) std::round (tf * dec), Wf = W * dec;
            const int64 cf = (int64) pos - (Wf + L0) / 2;
            if (cf < 0 || cf + Wf + L0 + 4 >= (int64) x.size()) { out.push_back ((float) (fs / tf)); continue; }
            double v[7];
            for (int k = -3; k <= 3; ++k)
            {
                double s = 0; const int L = L0 + k;
                for (int j = 0; j < Wf; ++j) { const double q = (double) x[(size_t) (cf + j)] - x[(size_t) (cf + j + L)]; s += q * q; }
                v[k + 3] = s;
            }
            int m = 0; for (int k = 1; k < 7; ++k) if (v[k] < v[m]) m = k;
            double T = L0 + m - 3;
            if (m > 0 && m < 6) { const double den = v[m - 1] - 2 * v[m] + v[m + 1]; if (den > 0) T += jlimit (-0.5, 0.5, 0.5 * (v[m - 1] - v[m + 1]) / den); }
            out.push_back ((float) (sr / T));
        }
        return out;
    }

    /** Restauro voce: voce pulita -> degradata (BQ_DEGRADE) -> plugin; misura quanto l'uscita torna simile alla pulita.
        BQ_DEGRADE: elenco separato da virgole tra telefono, zoom, lp4k, eco, rumore, clip, codec, mic. Scrive c.f32 (pulita),
        x.f32 (degradata) e y.f32 (uscita allineata) in BQ_OUTDIR. */
    struct RestoreMetrics { double lo = 0, mid = 0, hi = 0, all = 0, ltLo = 0, ltMid = 0, ltHi = 0; String bands; };

    inline RestoreMetrics restoreMetrics (const Vec& ref, const Vec& sig, double sr)
    {
        const int order = 11, N = 1 << order, hop = N / 4;
        dsp::FFT fft (order);
        std::vector<float> a ((size_t) N * 2), b ((size_t) N * 2), w ((size_t) N);
        for (int i = 0; i < N; ++i) w[(size_t) i] = (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
        std::vector<double> cen;
        for (double f = 63.0; f <= 16001.0; f *= std::pow (2.0, 1.0 / 3.0)) cen.push_back (f);
        const int nb = (int) cen.size();
        std::vector<std::vector<double>> fr, fs;
        std::vector<double> en;
        const size_t len = jmin (ref.size(), sig.size());
        for (size_t s = 0; s + (size_t) N <= len; s += (size_t) hop)
        {
            for (int i = 0; i < N; ++i) { a[(size_t) i] = ref[s + (size_t) i] * w[(size_t) i]; b[(size_t) i] = sig[s + (size_t) i] * w[(size_t) i]; }
            std::fill (a.begin() + N, a.end(), 0.0f); std::fill (b.begin() + N, b.end(), 0.0f);
            fft.performRealOnlyForwardTransform (a.data(), true);
            fft.performRealOnlyForwardTransform (b.data(), true);
            std::vector<double> ra ((size_t) nb), rb ((size_t) nb);
            double e = 0;
            for (int k = 0; k <= N / 2; ++k) e += (double) a[(size_t) (2 * k)] * a[(size_t) (2 * k)] + (double) a[(size_t) (2 * k + 1)] * a[(size_t) (2 * k + 1)];
            for (int j = 0; j < nb; ++j)
            {
                const int k0 = jmax (1, (int) std::floor (cen[(size_t) j] * std::pow (2.0, -1.0 / 6.0) * N / sr));
                const int k1 = jmax (k0 + 1, (int) std::ceil (cen[(size_t) j] * std::pow (2.0, 1.0 / 6.0) * N / sr));
                double pa = 0, pb = 0;
                for (int k = k0; k < k1; ++k)
                {
                    pa += (double) a[(size_t) (2 * k)] * a[(size_t) (2 * k)] + (double) a[(size_t) (2 * k + 1)] * a[(size_t) (2 * k + 1)];
                    pb += (double) b[(size_t) (2 * k)] * b[(size_t) (2 * k)] + (double) b[(size_t) (2 * k + 1)] * b[(size_t) (2 * k + 1)];
                }
                ra[(size_t) j] = pa / (k1 - k0); rb[(size_t) j] = pb / (k1 - k0);
            }
            fr.push_back (ra); fs.push_back (rb); en.push_back (e);
        }
        RestoreMetrics m;
        if (fr.empty()) return m;
        const double emax = *std::max_element (en.begin(), en.end());
        // guadagno globale: allineato sui medi (300-3400 Hz) a lungo termine
        std::vector<double> lta ((size_t) nb, 0.0), ltb ((size_t) nb, 0.0);
        int na = 0;
        for (size_t f = 0; f < fr.size(); ++f)
            if (en[f] > emax * 1.0e-4) { ++na; for (int j = 0; j < nb; ++j) { lta[(size_t) j] += fr[f][(size_t) j]; ltb[(size_t) j] += fs[f][(size_t) j]; } }
        double off = 0; int no = 0;
        for (int j = 0; j < nb; ++j) if (cen[(size_t) j] >= 300 && cen[(size_t) j] <= 3400) { off += 10 * std::log10 ((lta[(size_t) j] + 1e-30) / (ltb[(size_t) j] + 1e-30)); ++no; }
        off /= jmax (1, no);
        double s[3] {}; int c[3] {};
        for (size_t f = 0; f < fr.size(); ++f)
        {
            if (en[f] <= emax * 1.0e-4) continue;
            for (int j = 0; j < nb; ++j)
            {
                // errore per banda, con un pavimento a -60 dB dal picco (le pause non pesano)
                const double fl = emax * 1.0e-5 / N;   // sotto -50 dB dal picco non conta (inudibile dopo il parlato)
                const double da = 10 * std::log10 (fr[f][(size_t) j] + fl), dbv = 10 * std::log10 (fs[f][(size_t) j] * std::pow (10.0, off / 10.0) + fl);
                const int r = cen[(size_t) j] < 250 ? 0 : cen[(size_t) j] < 4000 ? 1 : 2;
                s[r] += std::abs (da - dbv); ++c[r];
            }
        }
        m.lo = s[0] / jmax (1, c[0]); m.mid = s[1] / jmax (1, c[1]); m.hi = s[2] / jmax (1, c[2]);
        m.all = (s[0] + s[1] + s[2]) / jmax (1, c[0] + c[1] + c[2]);
        double l[3] {}; int lc[3] {};
        for (int j = 0; j < nb; ++j)
        {
            const double d = 10 * std::log10 ((ltb[(size_t) j] + 1e-30) / (lta[(size_t) j] + 1e-30)) + off;
            const int r = cen[(size_t) j] < 250 ? 0 : cen[(size_t) j] < 4000 ? 1 : 2;
            l[r] += std::abs (d); ++lc[r];
            m.bands << String (cen[(size_t) j] >= 1000 ? String (cen[(size_t) j] / 1000.0, 1) + "k" : String (roundToInt (cen[(size_t) j]))) << ":" << String (d, 1) << " ";
        }
        m.ltLo = l[0] / jmax (1, lc[0]); m.ltMid = l[1] / jmax (1, lc[1]); m.ltHi = l[2] / jmax (1, lc[2]);
        return m;
    }

    inline Vec degradeVoice (const Vec& clean, double sr, const StringArray& what)
    {
        Vec x = clean;
        auto biq = [&] (Vec& v, double f, double q, int type)   // 0 passa-basso, 1 passa-alto, 2 picco (+q = dB)
        {
            const double w0 = MathConstants<double>::twoPi * f / sr, cw = std::cos (w0);
            double b0, b1, b2, a0, a1, a2;
            if (type == 2)
            {
                const double A = std::pow (10.0, q / 40.0), al = std::sin (w0) / 2.0;
                b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A;
            }
            else
            {
                const double al = std::sin (w0) / (2.0 * q);
                b0 = type == 0 ? (1 - cw) / 2 : (1 + cw) / 2; b1 = type == 0 ? 1 - cw : -(1 + cw); b2 = b0; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al;
            }
            b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
            double z1 = 0, z2 = 0;
            for (auto& s : v) { const double y = b0 * s + z1; z1 = b1 * s - a1 * y + z2; z2 = b2 * s - a2 * y; s = (float) y; }
        };
        auto steep = [&] (Vec& v, double f, int type) { for (double q : { 0.51, 0.6, 0.9, 2.56 }) biq (v, f, q, type); };   // 8 poli
        Random rnd (11);
        double act = 0; int na = 0;
        for (size_t i = 0; i + 480 < clean.size(); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += clean[i + k] * clean[i + k]; e /= 480; if (e > 1e-6) { act += e; ++na; } }
        const double rmsAct = std::sqrt (act / jmax (1, na));
        for (auto& d : what)
        {
            if (d == "telefono") { steep (x, 300.0, 1); steep (x, 3400.0, 0); }
            else if (d == "zoom") { steep (x, 7000.0, 0); biq (x, 90.0, 0.707, 1); }
            else if (d == "lp4k") steep (x, 4000.0, 0);
            else if (d == "fondo")   // fondo di rumore bianco 60 dB sotto la voce (come un file vero: niente residui a -90 dB)
                for (auto& s : x) s += (float) (rmsAct * 0.001 * (rnd.nextFloat() * 2.0 - 1.0) * 1.732);
            else if (d == "mic") { steep (x, 250.0, 1); biq (x, 3500.0, 6.0, 2); steep (x, 9000.0, 0); biq (x, 1200.0, -5.0, 2); }
            else if (d == "rumore")
            {
                double p1 = 0, p2 = 0;   // rumore rosa-ish a 12 dB sotto la voce, piu' ronzio di ventola
                for (size_t i = 0; i < x.size(); ++i)
                {
                    const double wn = rnd.nextFloat() * 2.0 - 1.0;
                    p1 = 0.97 * p1 + 0.03 * wn; p2 = 0.6 * p2 + 0.4 * wn;
                    x[i] += (float) (rmsAct * std::pow (10.0, -12.0 / 20.0) * (2.2 * p1 + 0.5 * p2 + 0.25 * std::sin (MathConstants<double>::twoPi * 120.0 * i / sr)));
                }
            }
            else if (d == "eco")
            {
                // stanza: 6 filtri a pettine paralleli (T60 circa 0,7 s) + 2 passa-tutto, mandata a -3 dB
                const int dl[6] = { 1557, 1617, 1491, 1422, 1277, 1356 };
                std::vector<Vec> buf; for (int k : dl) buf.emplace_back ((size_t) k, 0.0f);
                int idx[6] {}; double lp[6] {};
                const int ad[2] = { 225, 556 }; std::vector<Vec> ab; for (int k : ad) ab.emplace_back ((size_t) k, 0.0f); int ai[2] {};
                for (auto& s : x)
                {
                    double acc = 0;
                    for (int k = 0; k < 6; ++k)
                    {
                        const double g = std::pow (10.0, -3.0 * dl[k] / (0.7 * sr));
                        const double o = buf[(size_t) k][(size_t) idx[k]];
                        lp[k] = 0.75 * o + 0.25 * lp[k];
                        buf[(size_t) k][(size_t) idx[k]] = (float) (s + g * lp[k]);
                        idx[k] = (idx[k] + 1) % dl[k];
                        acc += o;
                    }
                    double y = acc / 6.0;
                    for (int k = 0; k < 2; ++k)
                    {
                        const double bo = ab[(size_t) k][(size_t) ai[k]];
                        const double v = y + 0.5 * bo;
                        ab[(size_t) k][(size_t) ai[k]] = (float) v;
                        ai[k] = (ai[k] + 1) % ad[k];
                        y = bo - 0.5 * v;
                    }
                    s = (float) (s + 2.0 * y);
                }
            }
            else if (d == "clip")
            {
                float pk = 0; for (auto s : x) pk = jmax (pk, std::abs (s));
                const float lim = pk * 0.3f;
                for (auto& s : x) s = jlimit (-lim, lim, s);
            }
            else if (d == "buco")
            {
                // banda dei medi persa (1,4-2,4 kHz), come certi codec che scartano una banda intera
                const int order = 10, N = 1 << order;
                dsp::FFT fft (order);
                Vec out (x.size(), 0.0f), buf ((size_t) N * 2);
                std::vector<float> w ((size_t) N);
                for (int i = 0; i < N; ++i) w[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
                for (size_t s = 0; s + (size_t) N <= x.size(); s += (size_t) N / 2)
                {
                    for (int i = 0; i < N; ++i) buf[(size_t) i] = x[s + (size_t) i] * w[(size_t) i];
                    std::fill (buf.begin() + N, buf.end(), 0.0f);
                    fft.performRealOnlyForwardTransform (buf.data(), true);
                    for (int k = 0; k <= N / 2; ++k) { const double f = k * sr / N; if (f >= 1400 && f <= 2400) buf[(size_t) (2 * k)] = buf[(size_t) (2 * k + 1)] = 0.0f; }
                    fft.performRealOnlyInverseTransform (buf.data());
                    for (int i = 0; i < N; ++i) out[s + (size_t) i] += buf[(size_t) i] * w[(size_t) i];
                }
                x = out;
            }
            else if (d == "codec")
            {
                // codec povero: passa-basso a 11 kHz e bin deboli azzerati (buchi), finestre da 1024 al 50%
                steep (x, 11000.0, 0);
                const int order = 10, N = 1 << order;
                dsp::FFT fft (order);
                Vec out (x.size(), 0.0f), buf ((size_t) N * 2);
                std::vector<float> w ((size_t) N);
                for (int i = 0; i < N; ++i) w[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
                for (size_t s = 0; s + (size_t) N <= x.size(); s += (size_t) N / 2)
                {
                    for (int i = 0; i < N; ++i) buf[(size_t) i] = x[s + (size_t) i] * w[(size_t) i];
                    std::fill (buf.begin() + N, buf.end(), 0.0f);
                    fft.performRealOnlyForwardTransform (buf.data(), true);
                    float mx = 0; for (int k = 0; k <= N / 2; ++k) mx = jmax (mx, buf[(size_t) (2 * k)] * buf[(size_t) (2 * k)] + buf[(size_t) (2 * k + 1)] * buf[(size_t) (2 * k + 1)]);
                    for (int k = 0; k <= N / 2; ++k)
                    {
                        const float pw = buf[(size_t) (2 * k)] * buf[(size_t) (2 * k)] + buf[(size_t) (2 * k + 1)] * buf[(size_t) (2 * k + 1)];
                        const double f = k * sr / N;
                        if (pw < mx * (f > 4000 ? 3.0e-3f : 3.0e-4f)) { buf[(size_t) (2 * k)] = 0; buf[(size_t) (2 * k + 1)] = 0; }
                    }
                    fft.performRealOnlyInverseTransform (buf.data());
                    for (int i = 0; i < N; ++i) out[s + (size_t) i] += buf[(size_t) i] * w[(size_t) i];
                }
                x = out;
            }
        }
        return x;
    }

    inline String restoreEval (AudioPluginInstance& p, const File& wav)
    {
        String out;
        const double sr = 48000.0;
        auto& params = p.getParameters();
        for (auto& kv : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("BQ_SET", ""), ";", ""))
        {
            const int i = kv.upToFirstOccurrenceOf ("=", false, false).trim().getIntValue();
            const auto val = kv.fromFirstOccurrenceOf ("=", false, false).trim();
            if (! isPositiveAndBelow (i, params.size()) || val.isEmpty()) continue;
            if (val.startsWithChar ('@')) { if (auto* rp = dynamic_cast<RangedAudioParameter*> (params[i])) rp->setValueNotifyingHost (rp->convertTo0to1 (val.substring (1).getFloatValue())); }
            else params[i]->setValueNotifyingHost (val.getFloatValue());
            out << "SET [" << i << "] " << params[i]->getName (64) << " = " << params[i]->getCurrentValueAsText() << "\n";
        }
        AudioFormatManager afm; afm.registerBasicFormats();
        std::unique_ptr<AudioFormatReader> rd (afm.createReaderFor (wav));
        if (rd == nullptr) return out + "File audio non leggibile\n";
        const double secs = SystemStats::getEnvironmentVariable ("BQ_SECONDS", "40").getDoubleValue();
        const double skip = SystemStats::getEnvironmentVariable ("BQ_SKIP", "0").getDoubleValue();
        const int64 start = jmin (rd->lengthInSamples, (int64) (skip * rd->sampleRate));
        const int total = (int) jmin<int64> (rd->lengthInSamples - start, (int64) (rd->sampleRate * secs));
        AudioBuffer<float> fb ((int) rd->numChannels, total);
        rd->read (&fb, 0, total, start, true, true);
        Vec mono ((size_t) total);
        for (int i = 0; i < total; ++i) { float v = 0; for (int c = 0; c < fb.getNumChannels(); ++c) v += fb.getSample (c, i); mono[(size_t) i] = v / (float) fb.getNumChannels(); }
        Vec clean;
        if (std::abs (rd->sampleRate - sr) > 0.5)
        {
            const double ratio = rd->sampleRate / sr;
            clean.assign ((size_t) (total / ratio), 0.0f);
            LagrangeInterpolator li; li.process (ratio, mono.data(), clean.data(), (int) clean.size());
        }
        else clean = mono;
        double act = 0; int na = 0;
        for (size_t i = 0; i + 480 < clean.size(); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += clean[i + k] * clean[i + k]; e /= 480; if (e > 1e-7) { act += e; ++na; } }
        const double gl = std::pow (10.0, -20.0 / 20.0) / std::sqrt (act / jmax (1, na) + 1e-20);
        for (auto& x : clean) x = (float) (x * gl);
        const auto what = StringArray::fromTokens (SystemStats::getEnvironmentVariable ("BQ_DEGRADE", ""), ",", "");
        const Vec x = degradeVoice (clean, sr, what);
        p.prepareToPlay (sr, 256);
        Probe pr { p };
        const int dd = jmax (0, p.getLatencySamples());
        auto o = pr.run (x);
        Vec al (x.size(), 0.0f);
        for (size_t i = 0; i + (size_t) dd < o.size(); ++i) al[i] = o[i + (size_t) dd];
        // l'uscita del plugin finisce prima: la coda (latenza) manca, si confronta solo la parte comune
        const size_t L = al.size() > (size_t) dd ? al.size() - (size_t) dd : 0;
        Vec c2 (clean.begin(), clean.begin() + (ptrdiff_t) L), x2 (x.begin(), x.begin() + (ptrdiff_t) L), y2 (al.begin(), al.begin() + (ptrdiff_t) L);
        if (const File dir (SystemStats::getEnvironmentVariable ("BQ_OUTDIR", "")); dir.isDirectory())
        {
            dir.getChildFile ("c.f32").replaceWithData (c2.data(), c2.size() * sizeof (float));
            dir.getChildFile ("x.f32").replaceWithData (x2.data(), x2.size() * sizeof (float));
            dir.getChildFile ("y.f32").replaceWithData (y2.data(), y2.size() * sizeof (float));
            if (SystemStats::getEnvironmentVariable ("BQ_WAVOUT", "0") == "1")
                for (auto [nm, v] : { std::pair<const char*, const Vec*> { "pulita.wav", &c2 }, { "rovinata.wav", &x2 }, { "restaurata.wav", &y2 } })
                {
                    const File f = dir.getChildFile (nm);
                    f.deleteFile();
                    WavAudioFormat wf;
                    std::unique_ptr<OutputStream> os (f.createOutputStream().release());
                    const auto opts = AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (24);
                    if (auto wr = wf.createWriterFor (os, opts))
                    {
                        const float* chans[1] = { v->data() };
                        wr->writeFromFloatArrays (chans, 1, (int) v->size());
                    }
                }
        }
        const auto md = restoreMetrics (c2, x2, sr), mo = restoreMetrics (c2, y2, sr);
        auto line = [] (const char* n, const RestoreMetrics& m)
        {
            return String (n) + " errore per finestra (dB): bassi " + String (m.lo, 2) + ", medi " + String (m.mid, 2) + ", alti " + String (m.hi, 2) + ", tutto " + String (m.all, 2)
                 + " | timbro a lungo termine: bassi " + String (m.ltLo, 2) + ", medi " + String (m.ltMid, 2) + ", alti " + String (m.ltHi, 2) + "\n";
        };
        out << "degradazione: " << what.joinIntoString (",") << ", latenza " << dd << " campioni (" << String (dd / 48.0, 1) << " ms), CPU "
            << String (100.0 * pr.cpuSec / jmax (1e-9, pr.audioSec), 2) << " %\n";
        out << line ("DEGRADATA", md) << line ("RESTAURATA", mo);
        {
            // com'e' la "pulita": spettro a lungo termine e rumore di fondo (finestre piu' deboli rispetto alla mediana)
            std::vector<double> fe;
            for (size_t i = 0; i + 960 < c2.size(); i += 960) { double e = 0; for (int k = 0; k < 960; ++k) e += c2[i + (size_t) k] * c2[i + (size_t) k]; fe.push_back (10 * std::log10 (e / 960 + 1e-20)); }
            std::sort (fe.begin(), fe.end());
            if (! fe.empty()) out << "pulita: finestre 5%/50%/95% = " << String (fe[fe.size() / 20], 1) << " / " << String (fe[fe.size() / 2], 1) << " / " << String (fe[fe.size() * 19 / 20], 1) << " dB\n";
            auto ls = powerSpectrum (c2, 12);
            out << "pulita spettro:";
            for (double f : { 50.0, 80.0, 120.0, 200.0, 500.0, 1000.0, 2000.0, 4000.0, 6000.0, 8000.0, 10000.0, 12000.0, 14000.0, 16000.0, 18000.0, 20000.0 })
            { const int k = (int) (f * 4096 / sr); double s = 0; for (int j = jmax (1, k - 3); j <= k + 3; ++j) s += ls[(size_t) j]; out << " " << String (f / 1000.0, 2) << "k:" << String (10 * std::log10 (s / 7 + 1e-30), 0); }
            out << "\n";
        }
        out << "spettro degradata-pulita: " << md.bands << "\n" << "spettro restaurata-pulita: " << mo.bands << "\n";
        if (auto* vr = dynamic_cast<AuditionFx::VoiceRestore*> (&p))
        {
            out << "stato: " << vr->statusText() << "\n" << "f0:";
            for (int i = 0; i < 16; ++i) out << " " << i * 25 << ":" << vr->f0Hist[(size_t) i].load();
            out << "\n";
        }
        return out;
    }

    inline String run (const File& project, const String& nameSub, bool detailed = false, bool cmp = false, const File& wav = {}, int bands = 0)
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
        std::unique_ptr<AudioPluginInstance> own;   // "interno:<guid>": effetto integrato invece di uno della sessione
        if (nameSub.startsWith ("interno:"))
        {
            for (auto& inf : AuditionFx::infos())
                if (String (inf.guid) == nameSub.substring (8)) own = AuditionFx::create (AuditionFx::describe (inf));
            if (own == nullptr) return "Effetto integrato non trovato\n";
            out << "Effetto integrato: " << own->getName() << "\n";
        }
        else if (nameSub.startsWith ("file:"))
        {
            // plugin caricato direttamente dal file (anche se non e' in nessuna sessione)
            OwnedArray<PluginDescription> found;
            for (auto* f : fm.getFormats())
                if (f->fileMightContainThisPluginType (nameSub.substring (5)))
                    f->findAllTypesForFile (found, nameSub.substring (5));
            if (found.isEmpty()) return "Nessun plugin nel file\n";
            String err;
            own = fm.createPluginInstance (*found[0], 48000.0, 256, err);
            if (own == nullptr) return "Plugin non caricato: " + err + "\n";
            out << "Plugin: " << found[0]->descriptiveName << " (" << found[0]->manufacturerName << ", " << found[0]->pluginFormatName << " " << found[0]->version << ")\n";
            if (const File st (SystemStats::getEnvironmentVariable ("BQ_STATE", "")); st.existsAsFile())
            {
                MemoryBlock mb; st.loadFileAsData (mb);
                own->setStateInformation (mb.getData(), (int) mb.getSize());
            }
        }
        else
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
        if (own == nullptr && (slot == nullptr || slot->instance == nullptr)) return out + "Plugin non trovato o non caricato\n";
        auto& p = own != nullptr ? *own : *slot->instance;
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

        if (detailed || cmp || wav != File() || bands > 0)
        {
            int modeIdx = -1;
            for (int i = 0; i < params.size(); ++i) if (params[i]->getName (64).containsIgnoreCase ("mode")) modeIdx = i;
            if (bands == 6) return out + curveGrid (p, params);
            if (bands == 12) return out + restoreEval (p, wav);
            if (bands == 7) return out + compareDynFile (p, wav);
            if (bands == 10) return out + stereoGrTrace (p, wav, File (SystemStats::getEnvironmentVariable ("BQ_OUTDIR", "")));
            if (bands == 11)
            {
                // BQ_MAP=i,j,...: testo dei parametri per valori normalizzati da 0 a 1 (per capire le scale dei plugin)
                for (auto& s : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("BQ_MAP", ""), ",", ""))
                    if (const int i = s.getIntValue(); isPositiveAndBelow (i, params.size()))
                    {
                        out << "[" << i << "] " << params[i]->getName (64) << ":";
                        for (int k = 0; k <= 40; ++k) out << " " << String (k / 40.0, 3) << "=" << params[i]->getText ((float) (k / 40.0), 64);
                        out << "\n";
                    }
                // intonazione: parametri da BQ_SET ("indice=valore normalizzato" o "indice=@valore reale", separati da ";"),
                // ingresso = file audio (mono, livello BQ_LEVEL) o sintetico; scrive x.f32 e y.f32 (allineata) in BQ_OUTDIR
                for (auto& kv : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("BQ_SET", ""), ";", ""))
                {
                    const int i = kv.upToFirstOccurrenceOf ("=", false, false).trim().getIntValue();
                    const auto val = kv.fromFirstOccurrenceOf ("=", false, false).trim();
                    if (! isPositiveAndBelow (i, params.size()) || val.isEmpty()) continue;
                    if (val.startsWithChar ('@'))
                    {
                        if (auto* rp = dynamic_cast<RangedAudioParameter*> (params[i])) rp->setValueNotifyingHost (rp->convertTo0to1 (val.substring (1).getFloatValue()));
                    }
                    else params[i]->setValueNotifyingHost (val.getFloatValue());
                    out << "SET [" << i << "] " << params[i]->getName (64) << " = " << params[i]->getCurrentValueAsText() << "\n";
                }
                p.prepareToPlay (sr, 256);
                Vec base;
                if (wav.existsAsFile())
                {
                    AudioFormatManager afm; afm.registerBasicFormats();
                    std::unique_ptr<AudioFormatReader> rd (afm.createReaderFor (wav));
                    if (rd == nullptr) return out + "File audio non leggibile\n";
                    const int total = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 60));
                    AudioBuffer<float> fb ((int) rd->numChannels, total);
                    rd->read (&fb, 0, total, 0, true, true);
                    base.assign ((size_t) total, 0.0f);
                    for (int i = 0; i < total; ++i) { float v = 0; for (int c = 0; c < fb.getNumChannels(); ++c) v += fb.getSample (c, i); base[(size_t) i] = v / (float) fb.getNumChannels(); }
                    double act = 0; int na = 0;
                    for (size_t i = 0; i + 480 < base.size(); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += base[i + k] * base[i + k]; e /= 480; if (e > 1e-6) { act += e; ++na; } }
                    const double gl = std::pow (10.0, SystemStats::getEnvironmentVariable ("BQ_LEVEL", "-18").getDoubleValue() / 20.0) / std::sqrt (act / jmax (1, na) + 1e-20);
                    for (auto& x : base) x = (float) (x * gl);
                }
                else
                {
                    // sintetico: dente di sega filtrato (voce semplice) con glissando lento, vibrato e note stonate
                    const File syn (SystemStats::getEnvironmentVariable ("BQ_PITCHFILE", ""));
                    if (! syn.existsAsFile()) return out + "Manca il file audio o BQ_PITCHFILE\n";
                    // BQ_PITCHFILE: una frequenza (Hz) per ogni blocco di 48 campioni, testo separato da spazi; 0 = silenzio
                    auto f = StringArray::fromTokens (syn.loadFileAsString(), " \n\r\t", "");
                    f.removeEmptyStrings();
                    base.assign ((size_t) f.size() * 48, 0.0f);
                    double ph = 0.0, lp1 = 0.0, lp2 = 0.0, amp = 0.0;
                    // BQ_FORMANT=1: vocale sintetica (formanti a 700, 1200 e 2600 Hz) per misurare se il timbro si sposta
                    const bool formant = SystemStats::getEnvironmentVariable ("BQ_FORMANT", "0") == "1";
                    struct Res { double b0, a1, a2, z1 = 0, z2 = 0; };
                    std::vector<Res> res;
                    for (double fc : { 700.0, 1200.0, 2600.0 })
                    {
                        const double rr = std::exp (-MathConstants<double>::pi * 80.0 / sr), th = MathConstants<double>::twoPi * fc / sr;
                        res.push_back ({ 1.0 - rr, -2.0 * rr * std::cos (th), rr * rr });
                    }
                    for (int k = 0; k < f.size(); ++k)
                    {
                        const double hz = f[k].getDoubleValue();
                        for (int j = 0; j < 48; ++j)
                        {
                            amp += ((hz > 0 ? 0.25 : 0.0) - amp) * 0.002;
                            if (hz > 0) { ph += hz / sr; ph -= std::floor (ph); }
                            const double saw = 2.0 * ph - 1.0;
                            lp1 += (saw - lp1) * 0.25; lp2 += (lp1 - lp2) * 0.25;
                            double v = lp2;
                            if (formant)
                            {
                                double sum = 0.0;
                                for (auto& q : res) { const double y = q.b0 * saw - q.a1 * q.z1 - q.a2 * q.z2; q.z2 = q.z1; q.z1 = y; sum += y; }
                                v = sum * 2.0;
                            }
                            base[(size_t) (k * 48 + j)] = (float) (v * amp);
                        }
                    }
                }
                Probe pr { p };
                Vec nz (48000); { Random r (7); for (auto& x : nz) x = (r.nextFloat() * 2.0f - 1.0f) * 0.01f; }
                const int dd = jmax (0, p.getLatencySamples());
                auto o = pr.run (base);
                const File dir (SystemStats::getEnvironmentVariable ("BQ_OUTDIR", ""));
                dir.getChildFile ("x.f32").replaceWithData (base.data(), base.size() * sizeof (float));
                Vec al (base.size(), 0.0f);
                for (size_t i = 0; i + (size_t) dd < o.size(); ++i) al[i] = o[i + (size_t) dd];
                dir.getChildFile ("y.f32").replaceWithData (al.data(), al.size() * sizeof (float));
                if (SystemStats::getEnvironmentVariable ("BQ_F0", "1") == "1")
                {
                    const auto fx = f0Track (base, sr, 120);
                    auto ax = lastAperiodicity; ax.resize (fx.size(), 1.0f);
                    const auto fy = f0Track (al, sr, 120);
                    auto ay = lastAperiodicity; ay.resize (fy.size(), 1.0f);
                    dir.getChildFile ("ax.f32").replaceWithData (ax.data(), ax.size() * sizeof (float));
                    dir.getChildFile ("ay.f32").replaceWithData (ay.data(), ay.size() * sizeof (float));
                    dir.getChildFile ("fx.f32").replaceWithData (fx.data(), fx.size() * sizeof (float));
                    dir.getChildFile ("fy.f32").replaceWithData (fy.data(), fy.size() * sizeof (float));
                }
                return out + "latenza " + String (dd) + ", campioni " + String ((int) base.size()) + "\n";
            }
            if (bands == 9)
            {
                // voce normalizzata e uscita del plugin (allineata) in float32 binario, per l'analisi esterna
                AudioFormatManager afm; afm.registerBasicFormats();
                std::unique_ptr<AudioFormatReader> rd (afm.createReaderFor (wav));
                if (rd == nullptr) return out + "File audio non leggibile\n";
                const int total = (int) jmin<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 60));
                AudioBuffer<float> fb ((int) rd->numChannels, total);
                rd->read (&fb, 0, total, 0, true, true);
                Vec base ((size_t) total);
                for (int i = 0; i < total; ++i) { float v = 0; for (int c = 0; c < fb.getNumChannels(); ++c) v += fb.getSample (c, i); base[(size_t) i] = v / (float) fb.getNumChannels(); }
                double act = 0; int na = 0;
                for (size_t i = 0; i + 480 < base.size(); i += 480) { double e = 0; for (int k = 0; k < 480; ++k) e += base[i + k] * base[i + k]; e /= 480; if (e > 1e-6) { act += e; ++na; } }
                const double gl = std::pow (10.0, SystemStats::getEnvironmentVariable ("BQ_LEVEL", "-24").getDoubleValue() / 20.0) / std::sqrt (act / jmax (1, na) + 1e-20);
                for (auto& x : base) x = (float) (x * gl);
                Probe pr { p };
                Vec nz (48000); { Random r (7); for (auto& x : nz) x = (r.nextFloat() * 2.0f - 1.0f) * 0.01f; }
                const int dd = measureDelay (nz, pr.run (nz), 48000.0);
                auto o = pr.run (base);
                const File dir (SystemStats::getEnvironmentVariable ("BQ_OUTDIR", ""));
                dir.getChildFile ("x.f32").replaceWithData (base.data(), base.size() * sizeof (float));
                Vec al (base.size(), 0.0f);
                for (size_t i = 0; i + (size_t) dd < o.size(); ++i) al[i] = o[i + (size_t) dd];
                dir.getChildFile ("y.f32").replaceWithData (al.data(), al.size() * sizeof (float));
                return out + "ritardo " + String (dd) + ", campioni " + String ((int) base.size()) + "\n";
            }
            if (bands == 5)
            {
                for (auto& kv : StringArray::fromTokens (overrides, ",", ""))
                {
                    const auto key = kv.upToFirstOccurrenceOf ("=", false, false).trim();
                    if (key == "f") { stepFreq = kv.fromFirstOccurrenceOf ("=", false, false).getDoubleValue(); continue; }
                    if (key == "solo") { stepOnly = true; continue; }
                    if (key == "fase") { phaseOnly = true; continue; }
                    if (key == "burst") { burstOnly = true; continue; }
                    const int i = key.getIntValue();
                    if (isPositiveAndBelow (i, params.size()))
                    {
                        const auto val = kv.fromFirstOccurrenceOf ("=", false, false).trim();
                        if (val.startsWithChar ('@'))   // valore reale (Hz, dB, ...) invece che normalizzato
                        {
                            if (auto* rp = dynamic_cast<RangedAudioParameter*> (params[i])) rp->setValueNotifyingHost (rp->convertTo0to1 (val.substring (1).getFloatValue()));
                        }
                        else params[i]->setValueNotifyingHost (val.getFloatValue());
                        out << "SET [" << i << "] " << params[i]->getName (64) << " = " << params[i]->getCurrentValueAsText() << "\n";
                    }
                }
                return out + dynProbe (p);
            }
            if (bands == 4)
            {
                params[jmax (0, knob)]->setValueNotifyingHost (0.46f);
                if (modeIdx >= 0) params[modeIdx]->setValueNotifyingHost (1.0f);
                String s = "RIFERIMENTO\n" + clickShape (p);
                auto mine = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[9]));
                auto* vd = dynamic_cast<AuditionFx::VoiceDeepener*> (mine.get());
                mine->setRateAndBufferSizeDetails (48000.0, 256);
                AuditionFx::EffectBase::setReal (*vd->amount, 46.0f); vd->mode->setValueNotifyingHost (1.0f);
                mine->prepareToPlay (48000.0, 256);
                return out + s + "NOSTRO\n" + clickShape (*mine);
            }
            if (bands == 2 || bands == 3)
            {
                if (bands == 2)
                    return out + gainMap (p, [&] (int m, float a) { params[jmax (0, knob)]->setValueNotifyingHost (a); if (modeIdx >= 0) params[modeIdx]->setValueNotifyingHost ((float) m); });
                auto mine = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[9]));
                auto* vd = dynamic_cast<AuditionFx::VoiceDeepener*> (mine.get());
                mine->setRateAndBufferSizeDetails (48000.0, 256);
                return out + gainMap (*mine, [&] (int m, float a) { AuditionFx::EffectBase::setReal (*vd->amount, a * 100.0f); vd->mode->setValueNotifyingHost ((float) m); mine->prepareToPlay (48000.0, 256); });
            }
            if (bands > 0)
            {
                String s;
                for (int target = 0; target < 2; ++target)
                {
                    params[jmax (0, knob)]->setValueNotifyingHost (0.46f);
                    if (modeIdx >= 0) params[modeIdx]->setValueNotifyingHost (1.0f);
                    if (target == 0) s << "=== RIFERIMENTO (46%, Punchy) ===\n" << bandProbe (p);
                    else
                    {
                        auto mine = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[9]));
                        auto* vd = dynamic_cast<AuditionFx::VoiceDeepener*> (mine.get());
                        mine->setRateAndBufferSizeDetails (48000.0, 256);
                        AuditionFx::EffectBase::setReal (*vd->amount, 46.0f); vd->mode->setValueNotifyingHost (1.0f);
                        mine->prepareToPlay (48000.0, 256);
                        s << "\n=== NOSTRO ===\n" << bandProbe (*mine);
                    }
                }
                return out + s;
            }
            if (wav != File()) return out + compareFile (p, jmax (0, knob), modeIdx, wav, 46.0f, 1);
            return out + (cmp ? compare (p, jmax (0, knob), modeIdx) : details (p, jmax (0, knob), modeIdx));
        }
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
