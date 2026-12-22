#pragma once
// Controllo bassi: incrocio a 4 poli sulla banda bassa, compressore della banda bassa (con guadagno di compensazione)
// ed enhancer armonico in parallelo (passa-basso, saturazione tanh, passa-alto di 1 ordine). Latenza zero.
// Formule e costanti ricavate dalle misure di un "low end" processor commerciale (render offline a 48 kHz):
// il modello coincide con l'originale a -146..-160 dB (solo arrotondamento float) su voce, rumore e sinusoidi,
// compresi l'avvio (glide dei parametri e dissolvenza d'ingresso) e il filtro anti-continua solo sul canale sinistro.
// Incluso da AuditionEffects.h.

namespace AuditionFx
{
    class LowControl : public EffectBase
    {
    public:
        explicit LowControl (const Info& i) : EffectBase (i)
        {
            compressBelow = addFloat ("below",    "Comprimi sotto",      60.0f, 250.0f, 60.0f, "Hz", 0);
            enhanceFreq   = addFloat ("enhFreq",  "Frequenza enhance",   40.0f, 200.0f, 120.0f, "Hz", 0);
            enhance       = addFloat ("enhance",  "Enhance",              0.0f, 100.0f, 80.0f, "%", 0);
            lowGain       = addFloat ("lowGain",  "Guadagno bassi",     -12.0f,  24.0f,  0.0f, "dB", 1);
            outGain       = addFloat ("gain",     "Guadagno di output", -64.0f,  12.0f,  0.0f, "dB", 2);
            threshold     = addFloat ("thresh",   "Soglia",             -64.0f,   0.0f, -20.1f, "dB", 1);
            compOn        = addBool  ("compOn",   "Compressore", true);
            enhOn         = addBool  ("enhOn",    "Enhance attivo", true);
            soloLow       = addBool  ("solo",     "Solo bassi", false);
        }

        // costanti misurate
        static constexpr double xoverQ = 0.7, dcR = 0.9997, enhQ = 0.77, enhDrive = 12.0, enhKp = 20.3376715, enhPostC = 1.5;
        static constexpr double ratio = 4.0, attackS = 0.035, releaseS = 0.040, smoothS = 0.250, gain2A = 0.005, toggleA = 0.004;
        static constexpr double thrMin = -60.0;

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            setLatencySamples (0);
            aP   = 1.0 - std::exp (std::log (0.01) / (smoothS * sr));
            aAtt = 1.0 - std::exp (-std::log (9.0) / (attackS * sr));
            aRel = 1.0 - std::exp (-std::log (9.0) / (releaseS * sr));
            // stato iniziale come l'originale all'avvio: incrocio da 0 Hz, guadagni e quantita' da 0, uscita dal silenzio
            fc = 0.0; fcBuilt = -1.0; lg = 0.0; ogDb = 0.0; og = 0.0; amt = 0.0; xc = xe = xs = 0.0;
            for (auto& c : ch) c = {};
            dcX1 = dcY1 = 0.0;
            efNow = efMid = -1.0;
            meterA = 0.0f;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0) return;
            ScopedNoDenormals noDenormals;
            // valori agganciati al passo dei controlli dell'originale
            auto snap = [] (double v, double step) { return std::floor (v / step + 0.5) * step; };
            const double cbT  = snap (compressBelow->get(), 1.0);
            const double ef   = snap (enhanceFreq->get(), 1.0);
            const double amtT = snap (enhance->get(), 1.0) * 0.01;
            const double lgT  = snap (lowGain->get(), 0.1);
            const double ogT  = snap (outGain->get(), 0.01);
            const double thr  = jmax (thrMin, snap (threshold->get(), 0.1));
            const double tc = compOn->get() ? 1.0 : 0.0, te = enhOn->get() ? 1.0 : 0.0, ts = soloLow->get() ? 1.0 : 0.0;
            const double kEf = coef (6.0, sampleRate);
            auto designEnh = [this] (double f)
            {
                const double w0 = MathConstants<double>::twoPi * f / sampleRate, al = std::sin (w0) / (2.0 * enhQ), c = std::cos (w0), a0 = 1.0 + al;
                eb0 = (1.0 - c) * 0.5 / a0; eb1 = (1.0 - c) / a0; ea1 = -2.0 * c / a0; ea2 = (1.0 - al) / a0;
                pHp = 1.0 - std::sin (MathConstants<double>::twoPi * enhPostC * f / sampleRate);
            };
            if (efNow < 0.0) { efNow = efMid = ef; designEnh (ef); }   // primo valore: subito
            float* d[2] = { b.getWritePointer (0), nc > 1 ? b.getWritePointer (1) : nullptr };
            double maxGr = 0.0;
            for (int i = 0; i < n; ++i)
            {
                // smussatori comuni (prima si aggiornano, poi si usano)
                fc += aP * (cbT - fc);
                if (std::abs (fc - cbT) < 1.0e-7) fc = cbT;
                lg += aP * (lgT - lg);
                ogDb += aP * (ogT - ogDb);
                og += gain2A * (std::pow (10.0, ogDb / 20.0) - og);
                amt += aP * (amtT - amt);
                xc += toggleA * (tc - xc); xe += toggleA * (te - xe); xs += toggleA * (ts - xs);
                // incrocio: coefficienti ricalcolati ogni campione finche' la frequenza scorre (Direct Form I)
                if (fc != fcBuilt)
                {
                    fcBuilt = fc;
                    const double w = MathConstants<double>::twoPi * fc / sampleRate, al = std::sin (w) / (2.0 * xoverQ), cw = std::cos (w), a0 = 1.0 + al;
                    A1 = -2.0 * cw / a0; A2 = (1.0 - al) / a0;
                    lb0 = (1.0 - cw) * 0.5 / a0; lb1 = (1.0 - cw) / a0;
                    hb0 = (1.0 + cw) * 0.5 / a0; hb1 = -(1.0 + cw) / a0;
                }
                // frequenza dell'enhancer mossa: scorre in ~20 ms (due poli da 6 ms) ricalcolando i filtri, niente scatti
                if (efNow != ef)
                {
                    efMid = ef + kEf * (efMid - ef);
                    efNow = efMid + kEf * (efNow - efMid);
                    if (std::abs (efNow - ef) < 1.0e-3 && std::abs (efMid - ef) < 1.0e-3) efNow = efMid = ef;
                    designEnh (efNow);
                }
                const double gOut = og;
                for (int c = 0; c < nc; ++c)
                {
                    auto& s = ch[c];
                    const double v = d[c][i];
                    double L = v, H = v;
                    for (int k = 0; k < 2; ++k)
                    {
                        auto& f = s.lo[k];
                        const double o = lb0 * L + lb1 * f[0] + lb0 * f[1] - A1 * f[2] - A2 * f[3];
                        f[1] = f[0]; f[0] = L; f[3] = f[2]; f[2] = o; L = o;
                    }
                    for (int k = 0; k < 2; ++k)
                    {
                        auto& f = s.hi[k];
                        const double o = hb0 * H + hb1 * f[0] + hb0 * f[1] - A1 * f[2] - A2 * f[3];
                        f[1] = f[0]; f[0] = H; f[3] = f[2]; f[2] = o; H = o;
                    }
                    // compressore: rilevatore con segno (solo le semionde positive), ginocchio duro, rapporto 4:1,
                    // attacco/rilascio sulla riduzione in dB; il guadagno bassi e' la compensazione del compressore
                    double t = 0.0;
                    if (L > 0.0)
                    {
                        const double ov = 20.0 * std::log10 (L) - thr;
                        if (ov > 0.0) t = ov * (1.0 - 1.0 / ratio);
                    }
                    s.gr += (t > s.gr ? aAtt : aRel) * (t - s.gr);
                    maxGr = jmax (maxGr, s.gr);
                    const double Lc = L * std::pow (10.0, (lg - s.gr) / 20.0);
                    double low = xc * Lc + (1.0 - xc) * L;
                    // enhancer sulla banda bassa NON compressa: passa-basso (ef, Q 0,77) -> tanh -> passa-alto 1 polo
                    const double u = eb0 * L + eb1 * s.e[0] + eb0 * s.e[1] - ea1 * s.e[2] - ea2 * s.e[3];
                    s.e[1] = s.e[0]; s.e[0] = L; s.e[3] = s.e[2]; s.e[2] = u;
                    const double sat = std::tanh (enhDrive * u) / enhDrive;
                    const double h = pHp * (s.h1 + sat - s.s1);
                    s.s1 = sat; s.h1 = h;
                    low += xe * amt * enhKp * h;
                    double out = (low + (1.0 - xs) * H) * gOut;
                    if (c == 0)   // filtro anti-continua solo sul canale sinistro, ultimo stadio (come l'originale)
                    {
                        const double y = out - dcX1 + dcR * dcY1;
                        dcX1 = out; dcY1 = y; out = y;
                    }
                    d[c][i] = (float) out;
                }
            }
            meterA = (float) -maxGr;   // riduzione del compressore (dB, negativa)
            sanitize();
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *compressBelow, *enhanceFreq, *enhance, *lowGain, *outGain, *threshold;
        AudioParameterBool *compOn, *enhOn, *soloLow;

    private:
        struct Chan
        {
            double lo[2][4] {}, hi[2][4] {};   // DF1: x1, x2, y1, y2
            double e[4] {};                     // passa-basso dell'enhancer
            double s1 = 0.0, h1 = 0.0;          // passa-alto dopo la saturazione
            double gr = 0.0;                    // riduzione del compressore (dB)
        };
        void sanitize()
        {
            for (auto& c : ch)
            {
                bool bad = ! std::isfinite (c.gr) || ! std::isfinite (c.s1) || ! std::isfinite (c.h1);
                for (auto& f : c.lo) for (auto v : f) bad = bad || ! std::isfinite (v);
                for (auto& f : c.hi) for (auto v : f) bad = bad || ! std::isfinite (v);
                for (auto v : c.e) bad = bad || ! std::isfinite (v);
                if (bad) c = {};
            }
            if (! std::isfinite (dcX1) || ! std::isfinite (dcY1)) dcX1 = dcY1 = 0.0;
        }

        double sampleRate = 48000.0, aP = 0.0, aAtt = 0.0, aRel = 0.0;
        double fc = 0.0, fcBuilt = -1.0, lg = 0.0, ogDb = 0.0, og = 0.0, amt = 0.0, xc = 0.0, xe = 0.0, xs = 0.0;
        double A1 = 0.0, A2 = 0.0, lb0 = 0.0, lb1 = 0.0, hb0 = 0.0, hb1 = 0.0;
        double efNow = -1.0, efMid = -1.0, eb0 = 0.0, eb1 = 0.0, ea1 = 0.0, ea2 = 0.0, pHp = 0.0;
        double dcX1 = 0.0, dcY1 = 0.0;
        Chan ch[2];
    };
}
