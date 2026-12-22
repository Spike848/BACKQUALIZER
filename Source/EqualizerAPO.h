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
        double sampleRate = 48000.0;   // frequenza usata per progettare i filtri (l'editor la usa per disegnare la curva)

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

    /** Interpreta il testo di configurazione di Equalizer APO.
        storedIncludes: copie dei file "Include:" salvate nel progetto (percorso completo -> testo), usate se il file
        non esiste piu'; usedIncludes (se non nullo) riceve il testo di ogni file incluso letto.
        preferStored: usa le copie salvate senza leggere il disco quando ci sono (prepareToPlay: niente I/O). */
    inline std::shared_ptr<ApoProgram> parseApo (const String& text, double sr, const File& baseDir, int depth = 0,
                                                 const std::map<String, String>* storedIncludes = nullptr,
                                                 std::map<String, String>* usedIncludes = nullptr,
                                                 bool preferStored = false)
    {
        auto prog = std::make_shared<ApoProgram>();
        prog->sampleRate = sr;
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
                const auto rel = val.unquoted();
                // percorso relativo senza cartella di base (testo incollato): non si risolve dalla cartella corrente
                if (baseDir == File() && ! File::isAbsolutePath (rel))
                {
                    prog->warnings.add ("Include con percorso relativo ma cartella del file sconosciuta (usa \"Importa...\" o un percorso completo): " + val);
                    continue;
                }
                auto f = baseDir.getChildFile (rel);
                const auto incKey = f.getFullPathName();
                String subText;
                if (preferStored && storedIncludes != nullptr && storedIncludes->count (incKey) > 0) subText = storedIncludes->at (incKey);
                else if (f.existsAsFile()) subText = f.loadFileAsString();
                else if (storedIncludes != nullptr && storedIncludes->count (incKey) > 0) subText = storedIncludes->at (incKey);   // copia salvata nel progetto
                else { prog->warnings.add ("Include non trovato: " + val); continue; }
                if (usedIncludes != nullptr) (*usedIncludes)[incKey] = subText;
                auto sub = parseApo (subText, sr, f.getParentDirectory(), depth + 1, storedIncludes, usedIncludes, preferStored);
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

        std::shared_ptr<ApoProgram> getProgram() const { const SpinLock::ScopedLockType sl (progLock); return hasNext ? next.prog : cur.prog; }
        /** Avvisi dell'ultima ricostruzione (copia sotto lock: rebuild puo' girare sul thread audio in prepareToPlay). */
        StringArray getWarnings() const { const ScopedLock sl (configLock); return lastWarnings; }

        void prepareToPlay (double sr, int bs) override
        {
            {
                const ScopedLock rl (rebuildLock);   // rebuild puo' essere in corso sul thread dei messaggi
                sampleRate = sr;
                fadeBuf.setSize (2, jmax (4096, bs));
                dsp::ProcessSpec spec { sr, (uint32) jmax (1, bs), 1 };
                for (auto& c : conv) { c.reset(); c.prepare (spec); }
                const SpinLock::ScopedLockType sl (progLock);
                gainDb.reset();
                fadeLen = jmax (1, (int) std::lround (0.012 * sr));
                for (auto& m : firPos) m = -1;
            }
            rebuild (false, true);   // riusa le copie degli Include gia' lette: niente I/O su disco qui
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            // lock pieno (non "try"): il message thread lo tiene solo per scambiare due puntatori,
            // cosi' l'EQ non salta mai un blocco mentre si cambia configurazione
            const SpinLock::ScopedLockType sl (progLock);
            if (cur.prog == nullptr) return;
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            // configurazione cambiata: per 12 ms suonano la catena vecchia (col suo stato) e la nuova in dissolvenza,
            // con qualsiasi buffer. Una arrivata nel frattempo aspetta la fine. La FIR sfuma da sola (dsp::Convolution).
            if (fadePos < 0 && hasNext) { std::swap (prev, cur); std::swap (cur, next); hasNext = false; fadePos = 0; }
            const bool room = n <= fadeBuf.getNumSamples(), fade = fadePos >= 0 && prev.prog != nullptr && room;
            const double out = outGain->get(), ks = coef (glideMs, sampleRate.load());
            const bool moving = gainDb.start (out);
            const Glide gain0 = gainDb;   // ogni canale (e la catena vecchia) ripercorre la stessa curva
            // guadagno prima della FIR: tutto lineare, stesso risultato, e la dissolvenza include il preamp
            auto applyGain = [&] (float* d, double chDb)
            {
                gainDb = gain0;
                if (! moving) { FloatVectorOperations::multiply (d, (float) fromDb (chDb + out), n); return; }
                for (int i = 0; i < n; ++i) { gainDb.step (out, ks); d[i] *= (float) fromDb (chDb + gainDb.v); }
            };
            for (int c = 0; c < nc; ++c)
            {
                auto* d = b.getWritePointer (c);
                if (fade) fadeBuf.copyFrom (c, 0, d, n);
                runFilters (d, n, cur.prog->ch[c].filters, cur.states[c]);
                applyGain (d, cur.prog->ch[c].gainDb);
                if (fade)
                {
                    auto* o = fadeBuf.getWritePointer (c);
                    runFilters (o, n, prev.prog->ch[c].filters, prev.states[c]);
                    applyGain (o, prev.prog->ch[c].gainDb);
                    for (int i = 0; i < n; ++i) d[i] = o[i] + fadeWeight (fadePos + i, fadeLen) * (d[i] - o[i]);
                }
                // FIR accesa o spenta: entra ed esce in dissolvenza (firPos = 0 spenta .. fadeLen tutta accesa)
                const bool fOn = cur.fir[c];
                auto& pos = firPos[c];
                if (pos < 0 || ! room) pos = fOn ? fadeLen : 0;
                if (fOn && pos == 0) conv[c].reset();   // riattivata: via i buffer rimasti dall'ultima volta (reset() non alloca)
                if (fOn || pos > 0)
                {
                    const bool mixing = pos != (fOn ? fadeLen : 0);
                    if (mixing) fadeBuf.copyFrom (c, 0, d, n);
                    float* chans[1] = { d };
                    dsp::AudioBlock<float> blk (chans, 1, (size_t) n);
                    conv[c].process (dsp::ProcessContextReplacing<float> (blk));
                    if (mixing)
                    {
                        const auto* dry = fadeBuf.getReadPointer (c);
                        for (int i = 0; i < n; ++i)
                        {
                            pos = jlimit (0, fadeLen, pos + (fOn ? 1 : -1));
                            d[i] = dry[i] + (pos > 0 ? fadeWeight (pos - 1, fadeLen) : 0.0f) * (d[i] - dry[i]);
                        }
                    }
                }
                // protezione: uno stato non finito (NaN/inf) bloccherebbe i filtri per sempre
                auto& s = cur.states[c];
                if (! allFinite (s.data(), (int) s.size())) std::fill (s.begin(), s.end(), 0.0);
            }
            if (fadePos >= 0 && (! fade || (fadePos += n) >= fadeLen)) fadePos = -1;
        }

        void saveExtra (XmlElement& x) override
        {
            const ScopedLock sl (configLock);
            x.setAttribute ("apoName", sourceName);
            x.setAttribute ("apoDir", dir.getFullPathName());
            x.createNewChildElement ("APO")->addTextElement (config);
            // copia dei file "Include:": il progetto suona uguale anche se i file vengono spostati o cancellati
            for (auto& [path, text] : includeTexts)
            {
                auto* e = x.createNewChildElement ("APO_INCLUDE");
                e->setAttribute ("path", path);
                e->addTextElement (text);
            }
        }
        void loadExtra (const XmlElement& x) override
        {
            {
                std::map<String, String> inc;
                for (auto* e : x.getChildWithTagNameIterator ("APO_INCLUDE"))
                    inc[e->getStringAttribute ("path")] = e->getAllSubText();
                const ScopedLock sl (configLock);
                includeTexts = std::move (inc);
            }
            if (auto* e = x.getChildByName ("APO"))
                setConfig (e->getAllSubText(), File (x.getStringAttribute ("apoDir")), x.getStringAttribute ("apoName"));
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat* outGain;
        StringArray lastWarnings;

    private:
        /** Filtri biquad (DF2T) di un canale; lo stato ha 2 valori per filtro. */
        static void runFilters (float* d, int n, const std::vector<Biquad>& f, std::vector<double>& st)
        {
            const size_t nf = jmin (f.size(), st.size() / 2);
            if (nf == 0) return;
            for (int i = 0; i < n; ++i)
            {
                double x = d[i];
                for (size_t k = 0; k < nf; ++k)
                {
                    const auto& q = f[k];
                    const double y = q.b0 * x + st[2 * k];
                    st[2 * k]     = q.b1 * x - q.a1 * y + st[2 * k + 1];
                    st[2 * k + 1] = q.b2 * x - q.a2 * y;
                    x = y;
                }
                d[i] = (float) x;
            }
        }

        /** Ricostruisce filtri e FIR. Chiamata da prepareToPlay e dal thread dei messaggi (setConfig/loadExtra):
            rebuildLock la serializza; il thread audio non lo prende mai (scambio dei puntatori sotto progLock). */
        StringArray rebuild (bool fade = true, bool preferStored = false)
        {
            const ScopedLock rl (rebuildLock);
            const double sr = sampleRate.load();
            String text; File base;
            std::map<String, String> stored, used;
            { const ScopedLock sl (configLock); text = config; base = dir; stored = includeTexts; }
            auto prog = parseApo (text, sr, base, 0, &stored, &used, preferStored);
            { const ScopedLock sl (configLock); includeTexts = std::move (used); }

            Chain made;
            for (int c = 0; c < 2; ++c)
            {
                const bool fir = ! prog->ch[c].graphic.empty();
                if (fir)
                {
                    auto* p = prog.get();
                    conv[c].loadImpulseResponse (makeMinPhaseFir ([p, c] (double f) { return p->graphicDb (c, f); }, sr),
                                                 sr, dsp::Convolution::Stereo::no, dsp::Convolution::Trim::no,
                                                 dsp::Convolution::Normalise::no);
                }
                made.fir[c] = fir;
                made.states[c].assign (prog->ch[c].filters.size() * 2, 0.0);
            }
            StringArray warn = prog->warnings;
            made.prog = std::move (prog);
            {
                const SpinLock::ScopedLockType sl (progLock);
                if (! fade || cur.prog == nullptr) { std::swap (cur, made); hasNext = false; fadePos = -1; }
                else if (fadePos < 0 && ! hasNext) { std::swap (prev, cur); std::swap (cur, made); fadePos = 0; }   // dissolvenza dal prossimo blocco
                else if (fadePos == 0) std::swap (cur, made);              // la catena sostituita non ha mai suonato: si tiene quella vecchia
                else { std::swap (next, made); hasNext = true; }           // dissolvenza in corso: questa parte dopo
            }
            { const ScopedLock sl (configLock); lastWarnings = warn; }
            return warn;   // la catena scartata (in "made") viene liberata qui, fuori dal thread audio
        }

        /** Programma con il suo stato: si scambia tutto insieme sotto progLock (solo puntatori, nessuna allocazione). */
        struct Chain
        {
            std::shared_ptr<ApoProgram> prog;
            std::vector<double> states[2];
            bool fir[2] { false, false };
        };

        std::atomic<double> sampleRate { 48000.0 };
        CriticalSection rebuildLock;              // serializza rebuild (thread dei messaggi / prepareToPlay)
        mutable CriticalSection configLock;
        String config, sourceName;
        File dir;
        std::map<String, String> includeTexts;   // copie dei file inclusi (percorso completo -> testo), salvate nel progetto
        mutable SpinLock progLock;
        Chain cur, prev, next;                    // in uso, quella che sta sfumando via, quella in attesa
        bool hasNext = false;                     // questi e i prossimi: protetti da progLock
        int fadePos = -1, fadeLen = 576;          // dissolvenza tra configurazioni (campioni); -1 = nessuna
        int firPos[2] { -1, -1 };                 // quanto e' entrata la FIR: 0 .. fadeLen, -1 = da impostare al primo blocco
        Glide gainDb;
        AudioBuffer<float> fadeBuf;
        dsp::Convolution conv[2];   // partizioni uniformi: misurato piu' veloce di NonUniform con questa IR
    };
