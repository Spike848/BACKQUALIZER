// Equalizer APO: lettura dei file di configurazione (config.txt e preset di Peace/AutoEQ)
// Incluso dentro namespace AuditionFx (da AuditionEffects.h).

    struct ApoProgram
    {
        struct Channel
        {
            double gainDb = 0.0;
            std::vector<Biquad> filters;
            std::vector<std::vector<std::pair<double, double>>> graphic;   // curve GraphicEQ (Hz, dB)
        };
        Channel ch[2];
        StringArray warnings;
        int numFilters = 0;

        static double interpGraphic (const std::vector<std::pair<double, double>>& pts, double f)
        {
            if (pts.empty()) return 0.0;
            if (f <= pts.front().first) return pts.front().second;
            if (f >= pts.back().first) return pts.back().second;
            auto it = std::lower_bound (pts.begin(), pts.end(), f, [] (const std::pair<double, double>& p, double v) { return p.first < v; });
            auto a = *(it - 1), b = *it;
            const double t = (std::log (f) - std::log (a.first)) / jmax (1.0e-12, std::log (b.first) - std::log (a.first));
            return a.second + t * (b.second - a.second);
        }

        double graphicDb (int c, double f) const
        {
            double d = 0.0;
            for (auto& g : ch[c].graphic) d += interpGraphic (g, f);
            return d;
        }
    };

    /** Interpreta il testo di configurazione di Equalizer APO. */
    inline std::shared_ptr<ApoProgram> parseApo (const String& text, double sr, const File& baseDir, int depth = 0)
    {
        auto prog = std::make_shared<ApoProgram>();
        bool active[2] = { true, true };

        auto num = [] (const String& s) { return s.replaceCharacter (',', '.').getDoubleValue(); };

        for (auto rawLine : StringArray::fromLines (text))
        {
            auto line = rawLine.upToFirstOccurrenceOf ("#", false, false).trim();
            if (line.isEmpty()) continue;
            const auto key = line.upToFirstOccurrenceOf (":", false, false).trim().toLowerCase();
            const auto val = line.fromFirstOccurrenceOf (":", false, false).trim();

            if (key == "preamp")
            {
                const double g = num (val.upToFirstOccurrenceOf ("dB", false, true));
                for (int c = 0; c < 2; ++c) if (active[c]) prog->ch[c].gainDb += g;
            }
            else if (key == "channel")
            {
                auto toks = StringArray::fromTokens (val.toUpperCase(), " ,", "");
                if (toks.contains ("ALL")) { active[0] = active[1] = true; continue; }
                active[0] = toks.contains ("L") || toks.contains ("1") || toks.contains ("FL");
                active[1] = toks.contains ("R") || toks.contains ("2") || toks.contains ("FR");
            }
            else if (key == "include")
            {
                if (depth > 8) continue;
                auto f = baseDir.getChildFile (val.unquoted());
                if (! f.existsAsFile()) { prog->warnings.add ("Include non trovato: " + val); continue; }
                auto sub = parseApo (f.loadFileAsString(), sr, f.getParentDirectory(), depth + 1);
                for (int c = 0; c < 2; ++c)
                {
                    if (! active[c]) continue;
                    prog->ch[c].gainDb += sub->ch[c].gainDb;
                    for (auto& q : sub->ch[c].filters) prog->ch[c].filters.push_back (q);
                    for (auto& g : sub->ch[c].graphic) prog->ch[c].graphic.push_back (g);
                }
                prog->warnings.addArray (sub->warnings);
                prog->numFilters += sub->numFilters;
            }
            else if (key == "graphiceq")
            {
                std::vector<std::pair<double, double>> pts;
                for (auto& pair : StringArray::fromTokens (val, ";", ""))
                {
                    auto t = StringArray::fromTokens (pair.trim(), " \t", "");
                    t.removeEmptyStrings();
                    if (t.size() >= 2 && num (t[0]) > 0.0) pts.push_back ({ num (t[0]), num (t[1]) });
                }
                std::sort (pts.begin(), pts.end());
                if (! pts.empty())
                    for (int c = 0; c < 2; ++c) if (active[c]) prog->ch[c].graphic.push_back (pts);
            }
            else if (key.startsWith ("filter"))
            {
                auto t = StringArray::fromTokens (val, " \t", "");
                t.removeEmptyStrings();
                if (t.size() < 2) continue;
                if (t[0].equalsIgnoreCase ("OFF")) continue;
                int i = t[0].equalsIgnoreCase ("ON") ? 1 : 0;
                auto type = t[i++].toUpperCase();

                // pendenza opzionale: "LS 6dB", "HSC 12dB", "LSC 9 dB"
                double slopeDb = 0.0;
                if (i < t.size() && (t[i].endsWithIgnoreCase ("dB") || (i + 1 < t.size() && t[i + 1].equalsIgnoreCase ("dB")))
                    && t[i].containsAnyOf ("0123456789") && ! t[i].equalsIgnoreCase ("Fc"))
                {
                    slopeDb = num (t[i].upToFirstOccurrenceOf ("dB", false, true));
                    i += t[i].endsWithIgnoreCase ("dB") ? 1 : 2;
                }

                double fc = 1000.0, gain = 0.0, q = -1.0, bwOct = -1.0;
                for (int k = i; k < t.size(); ++k)
                {
                    const auto w = t[k].toLowerCase();
                    if (w == "fc" && k + 1 < t.size()) fc = num (t[++k]);
                    else if (w == "gain" && k + 1 < t.size()) gain = num (t[++k]);
                    else if (w == "q" && k + 1 < t.size()) q = num (t[++k]);
                    else if (w == "bw" && k + 2 < t.size()) { ++k; bwOct = num (t[++k]); }
                }
                if (q <= 0.0 && bwOct > 0.0) q = 1.0 / (2.0 * std::sinh (std::log (2.0) / 2.0 * bwOct));
                fc = jlimit (1.0, sr * 0.499, fc);

                std::vector<Biquad> made;
                if (type == "PK" || type == "PEQ" || type == "MODAL") made.push_back (Biquad::peak (sr, fc, q > 0 ? q : 1.0, gain));
                else if (type == "LP")  made.push_back (Biquad::pass2 (sr, fc, 0.70710678, false));
                else if (type == "HP")  made.push_back (Biquad::pass2 (sr, fc, 0.70710678, true));
                else if (type == "LPQ") made.push_back (Biquad::pass2 (sr, fc, q > 0 ? q : 0.70710678, false));
                else if (type == "HPQ") made.push_back (Biquad::pass2 (sr, fc, q > 0 ? q : 0.70710678, true));
                else if (type == "BP")  made.push_back (Biquad::bandPass (sr, fc, q > 0 ? q : 0.70710678));
                else if (type == "NO")  made.push_back (Biquad::notch (sr, fc, q > 0 ? q : 30.0));
                else if (type == "AP")  made.push_back (Biquad::allPass (sr, fc, q > 0 ? q : 0.70710678));
                else if (type == "LS" || type == "HS" || type == "LSC" || type == "HSC")
                {
                    const bool low = type.startsWith ("L");
                    if (type.length() == 2 && slopeDb == 6.0)
                        made.push_back (low ? Biquad::lowShelf1 (sr, fc, gain) : Biquad::highShelf1 (sr, fc, gain));
                    else if (type.length() == 2 && slopeDb == 12.0)
                        made.push_back (Biquad::shelfAlpha (sr, fc, gain, Biquad::alphaQ (sr, fc, 0.70710678), low));
                    else if (slopeDb > 0.0)
                        made.push_back (Biquad::shelfAlpha (sr, fc, gain, Biquad::alphaS (sr, fc, gain, slopeDb / 12.0), low));
                    else if (q > 0.0)
                        made.push_back (Biquad::shelfAlpha (sr, fc, gain, Biquad::alphaQ (sr, fc, q), low));
                    else if (type.length() == 2)
                        made.push_back (Biquad::shelfAlpha (sr, fc, gain, Biquad::alphaS (sr, fc, gain, 0.9), low));
                    else
                        made.push_back (Biquad::shelfAlpha (sr, fc, gain, Biquad::alphaQ (sr, fc, 0.70710678), low));
                }
                else { prog->warnings.addIfNotAlreadyThere ("Tipo di filtro non supportato: " + type); continue; }

                for (int c = 0; c < 2; ++c)
                    if (active[c]) for (auto& m : made) prog->ch[c].filters.push_back (m);
                ++prog->numFilters;
            }
            else if (key == "device" || key == "stage" || key == "eval" || key == "if" || key == "elseif" || key == "else" || key == "endif")
            {
                // istruzioni di contesto di APO: ignorate (si applica tutto)
            }
            else
            {
                prog->warnings.addIfNotAlreadyThere ("Istruzione ignorata: " + key);
            }
        }
        return prog;
    }

    /** Filtro FIR a fase minima (nessuna latenza) per le curve GraphicEQ. */
    inline AudioBuffer<float> makeMinPhaseFir (const std::function<double (double)>& dbAt, double sr)
    {
        constexpr int order = 13, N = 1 << order, taps = 4096;
        dsp::FFT fft (order);
        std::vector<std::complex<float>> a ((size_t) N), b ((size_t) N);
        for (int k = 0; k <= N / 2; ++k)
        {
            const double f = jmax (1.0, k * sr / N);
            const float lm = (float) (dbAt (f) * std::log (10.0) / 20.0);   // log naturale del modulo
            a[(size_t) k] = { lm, 0.0f };
            if (k > 0 && k < N / 2) a[(size_t) (N - k)] = { lm, 0.0f };
        }
        fft.perform (a.data(), b.data(), true);                             // cepstro reale
        for (int n = 0; n < N; ++n)
        {
            float c = b[(size_t) n].real();
            if (n > 0 && n < N / 2) c *= 2.0f;
            else if (n > N / 2) c = 0.0f;
            a[(size_t) n] = { c, 0.0f };
        }
        fft.perform (a.data(), b.data(), false);
        for (int k = 0; k < N; ++k) a[(size_t) k] = std::exp (b[(size_t) k]);
        fft.perform (a.data(), b.data(), true);

        AudioBuffer<float> ir (1, taps);
        for (int n = 0; n < taps; ++n)
        {
            float w = 1.0f;
            if (n > taps / 2) w = 0.5f * (1.0f + std::cos (MathConstants<float>::pi * (float) (n - taps / 2) / (float) (taps / 2)));
            ir.setSample (0, n, b[(size_t) n].real() * w);
        }
        return ir;
    }

    //==============================================================================
    class ApoEQ : public EffectBase
    {
    public:
        explicit ApoEQ (const Info& i) : EffectBase (i)
        {
            outGain = addFloat ("gain", "Guadagno di uscita", -30.0f, 30.0f, 0.0f, "dB", 1);
            config = "# Incolla qui una configurazione di Equalizer APO oppure usa \"Importa...\"\nPreamp: 0 dB\n";
        }

        String getConfig() const { const ScopedLock sl (configLock); return config; }
        String getSourceName() const { const ScopedLock sl (configLock); return sourceName; }

        StringArray setConfig (const String& text, const File& baseDir = {}, const String& name = {})
        {
            { const ScopedLock sl (configLock); config = text; if (name.isNotEmpty()) sourceName = name; if (baseDir != File()) dir = baseDir; }
            return rebuild();
        }

        StringArray importFile (const File& f)
        {
            return setConfig (f.loadFileAsString(), f.getParentDirectory(), f.getFileName());
        }

        std::shared_ptr<ApoProgram> getProgram() const { const SpinLock::ScopedLockType sl (progLock); return program; }

        void prepareToPlay (double sr, int bs) override
        {
            sampleRate = sr;
            dsp::ProcessSpec spec { sr, (uint32) jmax (1, bs), 1 };
            for (auto& c : conv) { c.reset(); c.prepare (spec); }
            rebuild();
        }

        void processBlock (AudioBuffer<float>& b, MidiBuffer&) override
        {
            // lock pieno (non "try"): il message thread lo tiene solo per scambiare due puntatori,
            // cosi' l'EQ non salta mai un blocco mentre si cambia configurazione
            const SpinLock::ScopedLockType sl (progLock);
            if (program == nullptr) return;
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            for (int c = 0; c < nc; ++c)
            {
                auto& ch = program->ch[c];
                auto* d = b.getWritePointer (c);
                auto& st = states[c];
                const size_t nf = jmin (ch.filters.size(), st.size() / 2);
                for (int i = 0; i < n; ++i)
                {
                    double x = d[i];
                    for (size_t k = 0; k < nf; ++k)
                    {
                        const auto& q = ch.filters[k];
                        const double y = q.b0 * x + st[2 * k];
                        st[2 * k]     = q.b1 * x - q.a1 * y + st[2 * k + 1];
                        st[2 * k + 1] = q.b2 * x - q.a2 * y;
                        x = y;
                    }
                    d[i] = (float) x;
                }
                if (firOn[c])
                {
                    float* chans[1] = { d };
                    dsp::AudioBlock<float> blk (chans, 1, (size_t) n);
                    conv[c].process (dsp::ProcessContextReplacing<float> (blk));
                }
                b.applyGain (c, 0, n, (float) fromDb (ch.gainDb + outGain->get()));
            }
        }

        void saveExtra (XmlElement& x) override
        {
            const ScopedLock sl (configLock);
            x.setAttribute ("apoName", sourceName);
            x.setAttribute ("apoDir", dir.getFullPathName());
            x.createNewChildElement ("APO")->addTextElement (config);
        }
        void loadExtra (const XmlElement& x) override
        {
            if (auto* e = x.getChildByName ("APO"))
                setConfig (e->getAllSubText(), File (x.getStringAttribute ("apoDir")), x.getStringAttribute ("apoName"));
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat* outGain;
        StringArray lastWarnings;

    private:
        StringArray rebuild()
        {
            String text; File base;
            { const ScopedLock sl (configLock); text = config; base = dir; }
            auto prog = parseApo (text, sampleRate, base);

            for (int c = 0; c < 2; ++c)
            {
                const bool fir = ! prog->ch[c].graphic.empty();
                if (fir)
                {
                    auto* p = prog.get();
                    conv[c].loadImpulseResponse (makeMinPhaseFir ([p, c] (double f) { return p->graphicDb (c, f); }, sampleRate),
                                                 sampleRate, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no,
                                                 dsp::Convolution::Normalise::no);
                }
                firOn[c] = fir;
            }

            std::vector<double> newStates[2];
            for (int c = 0; c < 2; ++c) newStates[c].assign (prog->ch[c].filters.size() * 2, 0.0);
            {
                const SpinLock::ScopedLockType sl (progLock);
                std::swap (program, prog);
                for (int c = 0; c < 2; ++c) std::swap (states[c], newStates[c]);
            }
            lastWarnings = program->warnings;
            return lastWarnings;   // il programma vecchio viene liberato qui, fuori dal thread audio
        }

        double sampleRate = 48000.0;
        CriticalSection configLock;
        String config, sourceName;
        File dir;
        mutable SpinLock progLock;
        std::shared_ptr<ApoProgram> program;
        std::vector<double> states[2];
        dsp::Convolution conv[2];   // partizioni uniformi: misurato piu' veloce di NonUniform con questa IR
        std::atomic<bool> firOn[2] { false, false };
    };
