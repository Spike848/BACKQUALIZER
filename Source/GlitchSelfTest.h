#pragma once
// Prove di "Voce a scatti" (Glitch.h): inclusa da DspSelfTest.h. Solo da soli: BQ_DSP_ONLY=glitch.

namespace GlitchSelfTest
{
    using namespace juce;
    using AuditionFx::Glitch;
    namespace G = GlitchDsp;

    inline std::unique_ptr<AudioPluginInstance> make (double sr, int bs, int channels = 2)
    {
        for (auto& i : AuditionFx::infos())
            if (i.kind == AuditionFx::Kind::glitch)
            {
                auto fx = std::make_unique<Glitch> (i);
                fx->setPlayConfigDetails (channels, channels, sr, bs);
                fx->prepareToPlay (sr, bs);
                return fx;
            }
        return {};
    }
    inline Glitch& of (std::unique_ptr<AudioPluginInstance>& p) { return static_cast<Glitch&> (*p); }
    inline void put (AudioParameterFloat* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }

    enum class Sig { sine, voice, words };
    /** sine = 220 Hz; voice = armoniche con nota che si muove; words = la stessa voce a parole, con pause. */
    inline std::vector<float> signal (Sig s, double sr, double secs)
    {
        std::vector<float> x ((size_t) (sr * secs));
        double ph = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / sr;
            if (s == Sig::sine) { x[i] = 0.5f * (float) (std::sin (MathConstants<double>::twoPi * 220.0 * t) * jmin (1.0, t / 0.05)); continue; }   // attacco dolce: suonato al contrario non deve sembrare un click
            ph += (135.0 + 22.0 * std::sin (t * 2.3)) / sr;
            double v = 0;
            for (int h = 1; h <= 24; ++h) { const double f = h * 140.0; v += std::sin (MathConstants<double>::twoPi * ph * h + h * h * 0.7) * (std::exp (-std::pow ((f - 620.0) / 420.0, 2.0)) + 0.35 * std::exp (-std::pow ((f - 2300.0) / 600.0, 2.0)) + 0.12); }
            double a = 0.16;
            if (s == Sig::words) { const double w = std::fmod (t, 0.62); a *= w < 0.36 ? std::sin (MathConstants<double>::pi * w / 0.36) : 0.0; }
            x[i] = (float) (v * a);
        }
        return x;
    }
    struct Out { std::vector<float> l, r; };
    template <typename Hook>
    Out render (Glitch& fx, const std::vector<float>& x, int bs, Hook hook, float right = 1.0f)
    {
        Out o; o.l = x; o.r = x;
        for (auto& v : o.r) v *= right;
        MidiBuffer m;
        const int nc = fx.getTotalNumOutputChannels();
        for (size_t p = 0; p < x.size(); p += (size_t) bs)
        {
            hook ((int64) p);
            const int n = (int) jmin ((size_t) bs, x.size() - p);
            float* ch[2] { o.l.data() + p, o.r.data() + p };
            AudioBuffer<float> b (ch, nc, n);
            fx.processBlock (b, m);
        }
        return o;
    }
    inline Out render (Glitch& fx, const std::vector<float>& x, int bs) { return render (fx, x, bs, [] (int64) {}); }
    inline float jump (const std::vector<float>& y, int64 a, int64 b)
    {
        float m = 0;
        for (int64 i = jmax ((int64) 2, a); i < jmin ((int64) y.size(), b); ++i) m = jmax (m, std::abs (y[(size_t) i] - 2.0f * y[(size_t) i - 1] + y[(size_t) i - 2]));
        return m;
    }
    inline void only (Glitch& fx, int kind, int start, int len, std::function<void (G::Block&)> f = {})
    {
        fx.changeBank ([&] (G::Bank& b)
        {
            b.s[0] = G::Scene();
            G::Block n; n.defaults (kind); n.start = (uint8) start; n.len = (uint8) len;
            if (f) f (n);
            b.add (0, n);
        });
    }

    inline String run()
    {
        String log; int bad = 0;
        auto check = [&] (const String& name, bool ok, const String& detail = {}) { log << (ok ? "  ok   " : "  ERRORE  ") << name << (detail.isEmpty() ? "" : ": " + detail) << "\n"; bad += ok ? 0 : 1; };

        // ---- 1. a riposo: identico bit per bit, latenza zero
        {
            const auto x = signal (Sig::voice, 48000.0, 3.0);
            auto a = make (48000.0, 256); of (a).changeBank ([] (G::Bank& b) { b.s[0].count = 0; });
            auto b = make (48000.0, 256); *of (b).play = false;
            auto c = make (48000.0, 256); put (of (c).amount, 0.0f);
            for (auto* q : { &a, &b, &c }) { const auto y = render (of (*q), x, 256); check (q == &a ? "schema vuoto = ingresso, bit per bit" : q == &b ? "fermo = ingresso, bit per bit" : "Quanto 0% = ingresso, bit per bit", y.l == x && y.r == x); }
            check ("latenza zero", a->getLatencySamples() == 0);
            // fuori dai blocchi: identico
            auto d = make (48000.0, 256); only (of (d), G::pitch, 4, 4);
            const auto y = render (of (d), x, 256);
            int64 diff = 0; for (int64 i = 0; i < 24000; ++i) diff += y.l[(size_t) i] != x[(size_t) i]; for (int64 i = 48000 + 400; i < 96000; ++i) diff += y.l[(size_t) i] != x[(size_t) i];
            check ("prima e dopo un blocco: campioni diversi", diff == 0, String (diff));
        }

        // ---- 2. bordi e giunte: salto piu' grande della seconda differenza, rispetto alla voce asciutta
        log << "  Salto massimo ai bordi / dentro al blocco (volte il segnale asciutto), sinusoide 220 Hz:\n";
        for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            const auto x = signal (Sig::sine, sr, 2.2);
            const float dry = jump (x, 0, (int64) x.size());
            String row; float worst = 0; int who = 0;
            for (int k = 1; k < G::chance; ++k)
            {
                auto fx = make (sr, 256); only (of (fx), k, 4, 8);
                const auto y = render (of (fx), x, 256).l;
                const auto s0 = (int64) (0.5 * sr), s1 = (int64) (1.5 * sr), m = (int64) (0.012 * sr);
                const float edge = jmax (jump (y, s0 - 4, s0 + m), jump (y, s1 - 4, s1 + m)) / dry, in = jump (y, s0 + m, s1 - 4) / dry;
                row << G::kinds()[(size_t) k].name << " " << String (edge, 2) << "/" << String (in, 2) << "  ";
                if (const float e = edge / jmax (1.0f, in); e > worst) { worst = e; who = k; }
            }
            log << "    " << roundToInt (sr) << " Hz: " << row << "\n";
            check ("nessun bordo peggiore dell'interno del blocco, " + String (roundToInt (sr)) + " Hz", worst < 1.6f, String (worst, 2) + " (" + G::kinds()[(size_t) who].name + ")");
        }

        // ---- 2b. ogni effetto fa davvero quello che dice (blocco da 0,5 a 1,5 s, 48 kHz)
        {
            const double sr = 48000.0;
            auto tone = [sr] (const std::vector<float>& y, double f, double a, double b) { double c = 0, s = 0, w = 0; const auto i0 = (int64) (a * sr), i1 = (int64) (b * sr); for (int64 i = i0; i < i1; ++i) { const double h = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * (double) (i - i0) / (double) (i1 - i0)), p = MathConstants<double>::twoPi * f * (double) i / sr; c += h * y[(size_t) i] * std::cos (p); s += h * y[(size_t) i] * std::sin (p); w += h; } return 2.0 * std::sqrt (c * c + s * s) / w; };
            auto rms = [sr] (const std::vector<float>& y, double a, double b) { double s = 0; const auto i0 = (int64) (a * sr), i1 = (int64) (b * sr); for (int64 i = i0; i < i1; ++i) s += (double) y[(size_t) i] * y[(size_t) i]; return std::sqrt (s / (double) (i1 - i0)); };
            auto corr = [] (const float* a, const float* b, int step, int len) { double c = 0, p = 1e-12, q = 1e-12; for (int i = 0; i < len; ++i) { const double u = a[i], v = b[i * step]; c += u * v; p += u * u; q += v * v; } return c / std::sqrt (p * q); };
            auto with = [&] (int kind, const std::vector<float>& x, std::function<void (G::Block&)> f) { auto fx = make (sr, 256); only (of (fx), kind, 4, 8, f); return render (of (fx), x, 256).l; };
            auto dB = [] (double v) { return Decibels::gainToDecibels ((float) v, -120.0f); };
            const auto sine = signal (Sig::sine, sr, 2.5), voice = signal (Sig::voice, sr, 2.5);
            { const auto y = with (G::repeat, voice, [] (G::Block& b) { b.v[4] = 0; }); const double c = corr (y.data() + 24000 + 6000 + 400, y.data() + 24000 + 12000 + 400, 1, 5200); check ("Ripeti: due ripetizioni uguali", c > 0.999, "somiglianza " + String (c, 5)); }
            { const auto y = with (G::repeat, sine, [] (G::Block& b) { b.v[4] = 12; }); const double t = tone (y, 440.0, 0.645, 0.735) / 0.5; check ("Ripeti, Intonazione +12 st: prima ripetizione a 440 Hz", t > 0.75, String (dB (t), 1) + " dB"); }
            { const auto y = with (G::tape, sine, [] (G::Block& b) { b.v[1] = G::t2; b.v[1] = G::t4; }); int z = 0; for (int i = 24000 + 11400; i < 24000 + 12600; ++i) z += (y[(size_t) i] > 0) != (y[(size_t) i - 1] > 0); const double f = z * 0.5 / (1200.0 / sr); check ("Nastro: a meta' frenata meta' intonazione", std::abs (f - 110.0) < 25.0, String (f, 0) + " Hz su 220"); check ("Nastro: da fermo silenzio", rms (y, 1.05, 1.45) < 1.0e-4, String (dB (rms (y, 1.05, 1.45)), 0) + " dB"); }
            { const auto y = with (G::reverse, voice, {}); const double c = corr (y.data() + 24600, voice.data() + 24000 - 36 - 600, -1, 10800); check ("Rovescio: la voce letta al contrario", c > 0.999, "somiglianza " + String (c, 5)); }
            for (float st : { -12.0f, 7.0f }) { const auto y = with (G::pitch, sine, [st] (G::Block& b) { b.v[0] = st; }); const double f = 220.0 * std::pow (2.0, st / 12.0), t = tone (y, f, 0.6, 1.4) / 0.5, o = tone (y, 220.0, 0.6, 1.4) / 0.5; check ("Tono " + String (st, 0) + " st: nota giusta", t > 0.8 && o < 0.1, String (f, 1) + " Hz a " + String (dB (t), 1) + " dB, nota vecchia " + String (dB (o), 1) + " dB"); }
            for (float hz : { 110.0f, 187.0f }) { const auto y = with (G::robot, voice, [hz] (G::Block& b) { b.v[0] = hz; }); double e1 = 0, e2 = 0; for (int h = 1; h <= 12; ++h) { e1 += tone (y, hz * h, 0.7, 1.3); e2 += tone (y, hz * (h + 0.5), 0.7, 1.3); } check ("Robot a " + String (hz, 0) + " Hz: voce su una nota sola", e1 > 6.0 * e2, "armoniche " + String (dB (e1 / e2), 1) + " dB sopra il resto"); }
            { auto x = voice; for (size_t i = 24500; i < x.size(); ++i) x[i] = 0; const auto y = with (G::hold, x, {}); const double a = rms (y, 0.55, 0.65), b = rms (y, 1.3, 1.45); check ("Allunga: la vocale resta anche se la voce tace", std::abs (dB (b / a)) < 2.0 && a > 0.05, "dopo 0,8 s " + String (dB (b / a), 1) + " dB"); }
            { const auto y = with (G::ring, sine, [] (G::Block& b) { b.v[0] = 100.0f; }); check ("Metallo: 220 Hz per 100 Hz = 120 e 320 Hz", tone (y, 120, 0.6, 1.4) > 0.28 && tone (y, 320, 0.6, 1.4) > 0.28 && tone (y, 220, 0.6, 1.4) < 0.01, String (dB (tone (y, 220, 0.6, 1.4) / 0.5), 0) + " dB a 220"); }
            { const auto y = with (G::gate, sine, [] (G::Block& b) { b.gate[1] = 0; }); check ("Taglia: passo chiuso muto, passo aperto intatto", rms (y, 0.632, 0.74) < 1.0e-4 && std::abs (dB (rms (y, 0.51, 0.56) / rms (sine, 0.51, 0.56))) < 0.1, String (dB (rms (y, 0.632, 0.74)), 0) + " dB"); }
            { const auto y = with (G::crush, voice, [] (G::Block& b) { b.v[1] = 6000; b.v[3] = 0; }); int same = 0; for (int i = 30000; i < 60000; ++i) same += y[(size_t) i] == y[(size_t) i - 1]; check ("Sgrana a 6 kHz: 7 campioni tenuti su 8", same > 30000 * 0.85, String (same / 300.0, 1) + " %"); }
            for (int t = 0; t < 4; ++t) { const auto y = with (G::dist, voice, [t] (G::Block& b) { b.v[0] = (float) t; }); const double d = dB (rms (y, 0.6, 1.4) / rms (voice, 0.6, 1.4)); check ("Distorci " + G::ctl (G::dist, 0).words[t] + ": stesso volume della voce", std::abs (d) < 3.0, String (d, 1) + " dB"); }
            { const auto y = with (G::filter, sine, [] (G::Block& b) { b.v[1] = 4000; b.v[2] = 80; b.v[3] = 0; }); check ("Filtro: aperto all'inizio, chiuso alla fine", rms (y, 0.52, 0.6) > 0.25 && rms (y, 1.4, 1.48) < 0.05, String (dB (rms (y, 1.4, 1.48) / 0.354), 1) + " dB alla fine"); }
            { std::vector<float> x ((size_t) (sr * 3.0), 0.0f); for (int i = 0; i < 2400; ++i) x[(size_t) (36000 + i)] = 0.5f * (float) (std::sin (i * 0.06) * std::sin (MathConstants<double>::pi * i / 2400.0)); auto fx = make (sr, 256); *of (fx).wait = false; only (of (fx), G::echo, 4, 8, [] (G::Block& b) { b.v[2] = 0; }); const auto y = render (of (fx), x, 256).l; const double a = rms (y, 1.125, 1.175), b = rms (y, 1.5, 1.55), c = rms (y, 1.3, 1.4); check ("Eco 1/8. a 120 BPM: ritorni a 375 e 750 ms", a > 0.05 && b > 0.015 && c < 1.0e-3, String (dB (b / a), 1) + " dB per giro"); }
            { const auto y = with (G::shuffle, voice, [] (G::Block& b) { b.v[4] = 0; b.v[5] = 0; b.v[0] = b.v[1] = G::t16; }); int found = 0; for (int q = 0; q < 8; ++q) { const int at = 24000 + 6000 * q; double best = 0; for (int back = 1; back <= 8; ++back) if (at - 6000 * back >= 0) best = jmax (best, corr (y.data() + at + 400, voice.data() + at + 400 - 6000 * back, 1, 5000)); found += best > 0.999; } check ("Rimescola: ogni pezzo viene dalla voce di prima", found == 8, String (found) + "/8"); }
            for (int kind : { (int) G::repeat, (int) G::hold })
            {
                auto x = voice; for (size_t i = 0; i < x.size(); ++i) x[i] += 0.05f * (float) std::sin (MathConstants<double>::twoPi * 3.0 * (double) i / sr);   // brontolio di microfono: preso nel pezzetto diventa una continua
                const auto y = with (kind, x, {}); double m = 0; for (int i = 36000; i < 66000; ++i) m += y[(size_t) i]; m = std::abs (m / 30000.0);
                check (String (kind == G::hold ? "Allunga" : "Ripeti") + ": nessuna continua dal brontolio", m < 0.003, String (dB (m), 1) + " dB, brontolio " + String (dB (0.05), 1) + " dB");
            }
            { const auto y = with (G::scratch, sine, {}); check ("Graffio: l'intonazione va su e giu'", tone (y, 220, 0.6, 1.4) < 0.25 && rms (y, 0.6, 1.4) > 0.3, "nota ferma " + String (dB (tone (y, 220, 0.6, 1.4) / 0.5), 1) + " dB"); }
        }

        // ---- 3. stesso risultato con ogni buffer e a ogni frequenza; ripetibile dal seme; niente DC, NaN o picchi
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            const auto x = signal (Sig::words, sr, sr > 100000.0 ? 3.0 : 5.0);
            float peak = 0; double dc = 0; int same = 0, again = 0, total = 0; float in = 0; for (float v : x) in = jmax (in, std::abs (v)); bool finite = true; String loud;
            for (int f = 0; f < (int) G::factories().size(); ++f)
            {
                auto go = [&] (int bs) { auto fx = make (sr, bs); of (fx).changeBank ([f] (G::Bank& b) { G::loadFactory (b, 0, f); }); put (of (fx).vary, 40.0f); put (of (fx).seed, 7.0f); return render (of (fx), x, bs); };
                const auto a = go (64), b = go (1000), c = go (64);
                same += a.l == b.l && a.r == b.r; again += a.l == c.l; ++total;
                double s = 0; float pk = 0;
                for (float v : a.l) { finite = finite && std::isfinite (v); pk = jmax (pk, std::abs (v)); s += v; }
                if (pk > peak) { peak = pk; loud = G::factories()[(size_t) f].name; }
                dc = jmax (dc, std::abs (s / (double) a.l.size()));
            }
            check ("schemi pronti a " + String (roundToInt (sr)) + " Hz: buffer 64 = 1000", same == total, String (same) + "/" + String (total));
            check ("  ripetibili", again == total); check ("  numeri validi", finite);
            check ("  picco " + String (Decibels::gainToDecibels (peak / in), 1) + " dB rispetto all'ingresso (" + loud + "), continua " + String (Decibels::gainToDecibels ((float) dc / in, -120.0f), 1) + " dB", peak / in < 2.0f && dc / in < 0.01);
        }

        // ---- 4. mono, un campione alla volta, canali uguali
        {
            const auto x = signal (Sig::words, 48000.0, 4.0);
            auto a = make (48000.0, 1, 1), b = make (48000.0, 512, 2);
            const auto y = render (of (a), x, 1).l; const auto z = render (of (b), x, 512);
            check ("mono con buffer 1 = stereo con buffer 512", y == z.l); check ("canali uguali restano uguali", z.l == z.r);
        }

        // ---- 5. silenzio: la coda finisce davvero
        {
            auto x = signal (Sig::voice, 48000.0, 20.0); std::fill (x.begin() + 96000, x.end(), 0.0f);
            auto fx = make (48000.0, 256); of (fx).changeBank ([] (G::Bank& b) { G::loadFactory (b, 0, 5); });
            const auto y = render (of (fx), x, 256).l; size_t last = 0; for (size_t i = 0; i < y.size(); ++i) if (y[i] != 0.0f) last = i;
            check ("eco: silenzio assoluto dopo", last < y.size() - 48000, String ((double) last / 48000.0 - 2.0, 2) + " s dalla fine della voce");
        }

        // ---- 6. comandi, scene e schemi cambiati di colpo mentre suona
        {
            const auto x = signal (Sig::sine, 48000.0, 24.0);
            const float dry = jump (x, 0, 48000);
            auto calm = [&] (const String& name, float limit, auto hook)
            {
                auto fx = make (48000.0, 256); Random r (5); auto& g = of (fx);
                // solo effetti che non aggiungono spigoli propri: ogni salto e' una giunta
                g.changeBank ([] (G::Bank& b) { for (int s : { 0, 1 }) { b.s[s] = G::Scene(); const int ks[2][4] = { { G::reverse, G::hold, G::pitch, G::repeat }, { G::scratch, G::tape, G::shuffle, G::filter } };
                    for (int i = 0; i < 4; ++i) { G::Block n; n.defaults (ks[s][i]); n.start = (uint8) (i * 4); n.len = 4; b.add (s, n); } } });
                const auto y = render (g, x, 256, [&] (int64 p) { if (p > 0 && p % (256 * 23) == 0) hook (g, r); }).l;
                const float j = jump (y, 0, (int64) y.size()) / dry;
                int64 at = 0; for (int64 i = 2; i < (int64) y.size(); ++i) if (std::abs (y[(size_t) i] - 2.0f * y[(size_t) i - 1] + y[(size_t) i - 2]) > j * dry * 0.99f) { at = i; break; }
                check (name, j < limit, "salto massimo " + String (j, 2) + " volte l'asciutto, a " + String ((double) at / 48000.0, 3) + " s");
            };
            calm ("nessun cambio", 7.0f, [] (Glitch&, Random&) {});
            calm ("scena cambiata di colpo", 7.0f, [] (Glitch& g, Random& r) { *g.launch = 0; *g.scene = r.nextInt (2); });
            calm ("tasti dal vivo a caso", 7.0f, [] (Glitch& g, Random& r) { *g.launch = 0; const int k[] = { 0, G::repeat, G::reverse, G::hold, G::pitch }; *g.pad = k[r.nextInt (5)]; });
            calm ("Mix, Quanto, Varia e Bordi a caso", 7.0f, [] (Glitch& g, Random& r) { put (g.mix, r.nextFloat() * 100.0f); put (g.amount, r.nextFloat() * 100.0f); put (g.vary, r.nextFloat() * 100.0f); put (g.smooth, 4.0f + r.nextFloat() * 30.0f); });
            calm ("tempo a caso", 7.0f, [] (Glitch& g, Random& r) { put (g.tempo, 60.0f + r.nextFloat() * 120.0f); });
            calm ("fermo e in moto", 7.0f, [] (Glitch& g, Random& r) { *g.play = r.nextBool(); });
            calm ("volume, pan, filtro e mix dei blocchi a caso", 9.0f, [] (Glitch& g, Random& r) { g.changeBank ([&r] (G::Bank& b) { for (int i = 0; i < b.s[0].count; ++i) { auto& q = b.s[0].b[i]; q.v[G::cVol] = -24.0f + 30.0f * r.nextFloat(); q.v[G::cPan] = 200.0f * r.nextFloat() - 100.0f; q.v[G::cMix] = 100.0f * r.nextFloat(); q.v[G::cType] = (float) r.nextInt (5); q.v[G::cFreq] = 200.0f + 3000.0f * r.nextFloat(); } }); });
            calm ("blocchi spostati e tolti", 7.0f, [] (Glitch& g, Random& r) { g.changeBank ([&r] (G::Bank& b) { auto& s = b.s[0]; if (s.count > 2 && r.nextFloat() < 0.3f) s.remove (s.b[r.nextInt (s.count)].id); auto& q = s.b[r.nextInt (s.count)]; q.start = (uint8) r.nextInt (12); q.lane = (uint8) r.nextInt (4); b.carve (0, q.id); }); });
        }

        // ---- 7. ingresso non valido
        {
            auto x = signal (Sig::voice, 48000.0, 5.0); for (size_t i = 60000; i < 60200; ++i) x[i] = i % 2 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
            auto fx = make (48000.0, 256); of (fx).changeBank ([] (G::Bank& b) { G::loadFactory (b, 0, 13); });
            const auto y = render (of (fx), x, 256).l; bool ok = true; for (float v : y) ok = ok && std::isfinite (v); check ("ingresso NaN e infinito: uscita valida", ok);
        }

        // ---- 8. salvataggio
        {
            auto a = make (48000.0, 256), b = make (48000.0, 256); auto& g = of (a); Random r (3);
            g.changeBank ([&r] (G::Bank& q) { for (int s = 0; s < 8; ++s) { q.s[s].beats = (uint8) (1 + s); G::generate (q, s, s * 91 + 5); G::randomSound (q.s[s].brush[1 + s], r); q.s[s].weight[3] = 0; } });
            put (g.swing, 40.0f); *g.scene = 5; *g.mode = 1;
            MemoryBlock m; a->getStateInformation (m); b->setStateInformation (m.getData(), (int) m.getSize()); a->setStateInformation (m.getData(), (int) m.getSize());   // anche il primo: 120 BPM riletti valgono 120,00001
            const auto p = g.copyBank(), q = of (b).copyBank(); int diff = 0;
            for (int s = 0; s < 8; ++s)
            {
                diff += p.s[s].count != q.s[s].count || p.s[s].beats != q.s[s].beats || p.s[s].divs != q.s[s].divs || std::memcmp (p.s[s].weight, q.s[s].weight, sizeof (p.s[s].weight)) != 0;
                for (int i = 0; i < jmin ((int) p.s[s].count, (int) q.s[s].count); ++i) diff += Glitch::write (p.s[s].b[i], true) != Glitch::write (q.s[s].b[i], true);
                for (int k = 1; k < G::numKinds; ++k) diff += Glitch::write (p.s[s].brush[k], false) != Glitch::write (q.s[s].brush[k], false);
            }
            check ("sessione: scene, blocchi e tasti tornano uguali", diff == 0 && of (b).scene->getIndex() == 5 && of (b).mode->getIndex() == 1 && std::abs (of (b).swing->get() - 40.0f) < 0.01f, String (diff) + " differenze, " + String ((int) m.getSize()) + " byte");
            const auto x = signal (Sig::words, 48000.0, 4.0);
            a->prepareToPlay (48000.0, 256); b->prepareToPlay (48000.0, 256);
            const auto ya = render (g, x, 256).l, yb = render (of (b), x, 256).l; size_t at = 0; while (at < ya.size() && ya[at] == yb[at]) ++at;
            check ("sessione: stesso suono", at == ya.size(), "swing " + String (g.swing->get() - of (b).swing->get(), 9) + ", primo campione diverso " + String ((int) at) + " di " + String ((int) ya.size()));
            MemoryBlock junk; const String t ("<x/>"); junk.append (t.toRawUTF8(), t.getNumBytesAsUTF8()); b->setStateInformation (junk.getData(), (int) junk.getSize());
        }

        // ---- 9. ritmo: a sillabe e a frasi
        {
            const auto x = signal (Sig::words, 48000.0, 8.0);
            auto fx = make (48000.0, 64); auto& g = of (fx); only (g, G::ring, 0, 2); *g.mode = 2;
            int starts = 0, was = 0; double late = 0;
            render (g, x, 64, [&] (int64 p) { const int now = g.engine.uiPlaying[0].load(); if (now != 0 && was == 0) { ++starts; const double t = std::fmod ((double) p / 48000.0, 0.62); late = jmax (late, t < 0.5 ? t : 0.0); } was = now; });
            check ("un blocco a sillaba: 13 parole", starts >= 12 && starts <= 14, String (starts) + " blocchi, ritardo massimo " + String (late * 1000.0, 0) + " ms (parole che crescono in 180 ms)");
        }

        // ---- 10. CPU
        for (int bs : { 64, 256 })
        {
            const auto x = signal (Sig::words, 48000.0, 10.0);
            String row; double worst = 0;
            auto cost = [&] (Glitch& g) { double best = 1e9; for (int t = 0; t < 3; ++t) { const auto t0 = Time::getHighResolutionTicks(); render (g, x, bs); best = jmin (best, Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) / 10.0 * 100.0); } return best; };
            for (int f = 0; f < (int) G::factories().size(); ++f) { auto fx = make (48000.0, bs); of (fx).changeBank ([f] (G::Bank& b) { G::loadFactory (b, 0, f); }); const double c = cost (of (fx)); worst = jmax (worst, c); row << G::factories()[(size_t) f].name << " " << String (c, 2) << "  "; }
            auto off = make (48000.0, bs); *of (off).play = false;
            log << "  CPU (% di un core) a 48 kHz, buffer " << bs << ": a riposo " << String (cost (of (off)), 2) << "; " << row << "\n";
            check ("CPU sotto il 5%", worst < 5.0, String (worst, 2) + " %");
        }
        log << (bad == 0 ? "  Tutto a posto.\n" : "  Prove fallite: " + String (bad) + "\n");
        return log;
    }
}
