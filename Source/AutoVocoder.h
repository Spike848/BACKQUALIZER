#pragma once
// Vocoder automatico: la portante non arriva da fuori ma la costruisce l'effetto stesso dalla voce che entra.
// Rileva l'intonazione (YIN leggero su un segnale filtrato e decimato), quantizza la nota alla tonalita'/scala
// (scelta o stimata da sola con i profili di Krumhansl), costruisce un accordo diatonico attorno alla melodia,
// lo suona con oscillatori band-limited (PolyBLEP) e lo modula con un banco di filtri passabanda (niente FFT,
// latenza zero). Le parti non intonate (consonanti) aggiungono rumore alla portante e lasciano passare le
// sibilanti della voce secca. Incluso da AuditionEffects.h (dopo PitchCorrector.h, di cui riusa le scale).

namespace AuditionFx
{
    class AutoVocoder : public EffectBase
    {
    public:
        static constexpr int maxBands = 40, maxNotes = 8, maxVoices = 7;

        explicit AutoVocoder (const Info& i) : EffectBase (i)
        {
            key       = addChoice ("key", juce::String (u8"Tonalit\u00e0"), keyNames(), 0);
            scale     = addChoice ("scale", "Scala", scaleNames(), 0);
            harmony   = addChoice ("harmony", "Armonia", harmonyNames(), 4);
            octave    = addFloat ("octave", "Ottava", -2.0f, 2.0f, 0.0f, "ott", 0);
            retune    = addFloat ("retune", "Retune", 0.0f, 300.0f, 15.0f, "ms", 0, 40.0f);
            wave      = addChoice ("wave", "Forma d'onda", { "Saw", "Supersaw", "Quadra", "Mix" }, 1);
            detune    = addFloat ("detune", "Detune", 0.0f, 100.0f, 30.0f, "%", 0);
            voices    = addFloat ("voices", "Voci per nota", 1.0f, 7.0f, 3.0f, "", 0);
            bands     = addFloat ("bands", "Bande", 12.0f, 40.0f, 28.0f, "", 0);
            formant   = addFloat ("formant", "Formante", -12.0f, 12.0f, 0.0f, "st", 1);
            attack    = addFloat ("attack", "Attacco", 0.5f, 50.0f, 3.0f, "ms", 1, 5.0f);
            release   = addFloat ("release", "Rilascio", 5.0f, 400.0f, 60.0f, "ms", 0, 80.0f);
            sibilance = addFloat ("sibilance", "Sibilanti", 0.0f, 100.0f, 50.0f, "%", 0);
            noise     = addFloat ("noise", "Rumore portante", 0.0f, 100.0f, 25.0f, "%", 0);
            width     = addFloat ("width", "Larghezza", 0.0f, 100.0f, 60.0f, "%", 0);
            mix       = addFloat ("mix", "Dry/Wet", 0.0f, 100.0f, 50.0f, "%", 0);
            outGain   = addFloat ("output", "Uscita", -24.0f, 12.0f, 0.0f, "dB", 1);
            lowCut    = addFloat ("lowcut", "Taglio bassi", 20.0f, 500.0f, 20.0f, "Hz", 0, 120.0f);
            presence  = addFloat ("presence", "Presenza", -12.0f, 12.0f, 0.0f, "dB", 1);
            chordHold = addFloat ("hold", "Tieni accordo", 0.0f, 1000.0f, 0.0f, "ms", 0, 200.0f);

            for (auto& c : chordNotes) c.store (-1);
            for (auto& l : bandLevels) l.store (0.0f);
            for (auto& f : bandHz) f.store (0.0f);
        }

        static StringArray keyNames()     { return PitchCorrector::keyNames(); }
        static StringArray scaleNames()   { return { "Maggiore", "Minore", "Cromatica", "Pentatonica maggiore", "Pentatonica minore", "Blues" }; }
        static StringArray harmonyNames()
        {
            return { "Unisono", "Ottava sotto", "Power (quinta + ottava sotto)", "Terza sopra", "Triade",
                     "Accordo pieno (settima)", "Coro (triade aperta)", "Ampio (Stan SB)" };
        }
        /** Note della scala (indici di scaleNames, bit 0 = tonica), dalle maschere di PitchCorrector. */
        static int relMask (int s)
        {
            static const int map[] = { 1, 2, 0, 6, 7, 8 };
            return PitchCorrector::scaleMask (map[jlimit (0, 5, s)]);
        }
        static int absMask (int rel, int root)
        {
            int m = 0;
            for (int k = 0; k < 12; ++k) if ((rel >> k) & 1) m |= 1 << ((k + root) % 12);
            return m;
        }
        static bool inMask (int m, int nt) { return ((m >> (((nt % 12) + 12) % 12)) & 1) != 0; }
        /** Sposta la nota di k gradi della scala (k < 0 = verso il basso). Una nota fuori scala conta il primo
            grado raggiunto come un passo. */
        static int stepScale (int nt, int k, int m)
        {
            if (m == 0 || k == 0) return nt;
            const int dir = k > 0 ? 1 : -1;
            int x = nt;
            for (int c = 0; c < std::abs (k); ++c)
            {
                int g = 0;
                do { x += dir; } while (! inMask (m, x) && ++g < 12);
            }
            return x;
        }

        // ---------------------------------------------------------------------------------------------------
        // Valori letti dall'editor (solo lettura, aggiornati dal thread audio)
        std::atomic<float> detectedNote { -1.0f };   // nota rilevata (midi frazionario), < 0 = non intonato
        std::atomic<float> voicing { 0.0f };         // 0..1: quanto la voce e' intonata in questo momento
        std::atomic<int> melodyNote { -1 };          // nota della melodia dopo la quantizzazione (midi)
        std::atomic<int> effectiveKey { 0 };         // tonalita' in uso (0 = C ... 11 = B), anche con "Auto"
        std::atomic<int> effectiveScale { 0 };       // scala in uso (indice di scaleNames)
        std::atomic<bool> keyDetected { false };     // con "Auto": true quando la tonalita' e' stata stimata
        std::array<std::atomic<int>, maxNotes> chordNotes;     // note suonate dalla portante (midi, ottava inclusa), -1 = vuota
        std::array<std::atomic<float>, maxBands> bandLevels;   // inviluppo di ogni banda (lineare), 0 oltre le bande attive
        std::array<std::atomic<float>, maxBands> bandHz;       // frequenza centrale (analisi) di ogni banda
        std::atomic<int> activeBands { 28 };

        // ------------------------------------------------------------------ preset
        int getNumPrograms() override { return 3; }
        int getCurrentProgram() override { return program; }
        const String getProgramName (int i) override { return i == 1 ? "Headlights" : i == 2 ? "Stan SB" : "Predefinito"; }
        void setCurrentProgram (int i) override
        {
            program = jlimit (0, 2, i);
            auto setF = [] (AudioParameterFloat* p, float v) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); };
            auto setC = [] (AudioParameterChoice* p, int v) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) v)); p->endChangeGesture(); };
            // la tonalita' non si tocca: si sceglie dal menu
            if (program == 1)
            {
                // Headlights: coro di armonie sotto la melodia, a scatto, supersaw largo, mescolato alla voce
                // (per la voce intonata come nel brano: metti l'autotune con Retune 0 prima del vocoder)
                setC (scale, 0); setC (harmony, 6); setC (wave, 1);
                setF (octave, 0.0f); setF (retune, 0.0f); setF (detune, 28.0f); setF (voices, 5.0f); setF (bands, 32.0f);
                setF (formant, 0.0f); setF (attack, 2.0f); setF (release, 45.0f); setF (sibilance, 60.0f); setF (noise, 20.0f);
                setF (width, 80.0f); setF (mix, 55.0f); setF (outGain, 0.0f);
                setF (lowCut, 20.0f); setF (presence, 0.0f); setF (chordHold, 0.0f);
            }
            else if (program == 2)
            {
                // Stan SB: ricavato sovrapponendo il nostro vocoder agli stem originali con la stessa voce dry (5 brani):
                // inviluppi rapidissimi (parlato nitido), 40 bande, rumore e sibilanti abbondanti, portante Mix, mono,
                // accordo aperto e tenuto sotto la melodia
                setC (scale, 0); setC (harmony, 7); setC (wave, 3);
                setF (octave, 0.0f); setF (retune, 0.0f); setF (detune, 10.0f); setF (voices, 1.0f); setF (bands, 40.0f);
                setF (formant, 0.0f); setF (attack, 2.0f); setF (release, 20.0f); setF (sibilance, 70.0f); setF (noise, 10.0f);
                setF (width, 0.0f); setF (mix, 65.0f); setF (outGain, 0.0f);
                setF (lowCut, 20.0f); setF (presence, 3.0f); setF (chordHold, 250.0f);
            }
            else
            {
                setC (scale, 0); setC (harmony, 4); setC (wave, 1);
                setF (octave, 0.0f); setF (retune, 15.0f); setF (detune, 30.0f); setF (voices, 3.0f); setF (bands, 28.0f);
                setF (formant, 0.0f); setF (attack, 3.0f); setF (release, 60.0f); setF (sibilance, 50.0f); setF (noise, 25.0f);
                setF (width, 60.0f); setF (mix, 50.0f); setF (outGain, 0.0f);
                setF (lowCut, 20.0f); setF (presence, 0.0f); setF (chordHold, 0.0f);
            }
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            setLatencySamples (0);
            fresh = true;                     // primi valori del timbro e del Dry/Wet: subito, senza scivolo
            for (int c = 0; c < 2; ++c) { eqA[c].reset(); eqB[c].reset(); eqS[c].reset(); }

            // rilevatore: passa-basso 4 poli a 1,5 kHz, poi decimazione a circa 8 kHz
            dec = jmax (1, (int) std::floor (sr / 8000.0));
            fsD = sr / dec;
            lpA.setLowPass (sr, 1500.0, 0.5412); lpB.setLowPass (sr, 1500.0, 1.3066);
            lpA.reset(); lpB.reset();
            dRing.fill (0.0f); dW = 0; decCount = 0;
            hop = jmax (32, (int) std::round (0.00267 * sr)); hopCount = 0;   // 128 campioni a 48 kHz

            for (int c = 0; c < 2; ++c)
            {
                hpA[(size_t) c].setHighPass (sr, 5000.0, 0.5412); hpB[(size_t) c].setHighPass (sr, 5000.0, 1.3066);
                sibDet.setHighPass (sr, 5000.0, 0.7071);
                hpA[(size_t) c].reset(); hpB[(size_t) c].reset();
            }

            curBands = -1; curFormant = 1.0e9f; curAtk = curRel = -1.0f;
            curBank = 0; swapPos = -1; chunkLeft = 0;
            swapWarm = (int) (0.06 * sr); swapFade = jmax (1, (int) (0.015 * sr));
            setBands (jlimit (12, maxBands, roundToInt (bands->get())), formant->get());
            curNv = -1; curNp = -1;

            for (int s = 0; s < maxNotes; ++s)
            {
                slotAmp[s] = slotAmpT[s] = 0.0f; slotLive[s] = false;
                slotCur[s] = slotTgt[s] = 60.0;
                for (int j = 0; j < maxVoices; ++j) { ph[s][j] = 0.5f + 0.5f * rnd(); inc[s][j] = 0.0f; }
                subPh[s] = 0.5f + 0.5f * rnd(); subInc[s] = 0.0f;
                chordNotes[(size_t) s].store (-1);
            }
            carNorm = normS = 1.0f;

            vSm = vTarget = 0.0f;
            agc = agcT = 1.0f; pIn = pOut = 0.0f;
            gainNow = (float) fromDb (outGain->get());
            vC   = (float) (1.0 - std::exp (-1.0 / (0.008 * sr)));
            ampC = (float) (1.0 - std::exp (-1.0 / (0.005 * sr)));
            pC   = (float) (1.0 - std::exp (-1.0 / (0.3 * sr)));
            pC2  = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));
            sibDet.reset(); sibHi = sibLo = 0.0f;
            agcC = (float) (1.0 - std::exp (-1.0 / (0.2 * sr)));
            gC   = (float) (1.0 - std::exp (-1.0 / (0.01 * sr)));

            for (auto& h : hist) h = 0.0;
            keyTimer = 0.0; keyKnown = false; haveGuess = false; autoKey = 0; autoMinor = false; pendKey = -1; pendCount = 0;
            haveChord = false; chordMask = 0; pendMel = -1; pendTime = 0.0;
            melody = -1; phraseBreak = true; unvoicedTime = 1.0; haveNote = false; jumpCount = 0; lastNote = jumpNote = 0.0;
            detectedNote.store (-1.0f); melodyNote.store (-1); voicing.store (0.0f);
            computeKeyScale();
            prepared = true;
        }

        /** Protezione finale: trasparente fino a -1 dBFS, poi curva morbida verso 0 dBFS (mai uno squadrato). */
        static float safeClip (float v) noexcept
        {
            const float a = std::abs (v), k = 0.891f;
            if (a <= k) return v;
            return std::copysign (k + (1.0f - k) * std::tanh ((a - k) / (1.0f - k)), v);
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            if (n == 0 || nc == 0 || ! prepared) return;
            ScopedNoDenormals noDenormals;
            const int np = nc;   // 1 = mono, 2 = stereo

            // parametri letti una volta per blocco (i ricalcoli solo quando cambiano)
            const int nb = jlimit (12, maxBands, roundToInt (bands->get()));
            const float fmt = formant->get();
            if (nb != curBands || fmt != curFormant) setBands (nb, fmt);
            const float atk = attack->get(), rel = release->get();
            if (atk != curAtk || rel != curRel) updateEnvelopes (atk, rel);
            const int wv = wave->getIndex();
            const int nv = wv == 0 ? 1 : jlimit (1, maxVoices, roundToInt (voices->get()));
            const float det = detune->get() * 0.01f, wid = np == 2 ? width->get() * 0.01f : 0.0f;
            if (nv != curNv || det != curDet || wid != curWid || wv != curWave || np != curNp) updateVoices (nv, det, wid, wv, np);
            const float nAmt = noise->get() * 0.01f, sib = sibilance->get() * 0.01f, mx = mix->get() * 0.01f;
            const float outT = (float) fromDb (outGain->get());
            // timbro dell'effetto: taglio bassi (24 dB/ottava) e presenza (campana larga a 2,2 kHz)
            const float lcT = lowCut->get(), prT = presence->get();
            toneT[0] = std::log (lcT); toneT[1] = lcT > 21.0f ? 1.0f : 0.0f; toneT[2] = prT; toneT[3] = std::abs (prT) > 0.05f ? 1.0f : 0.0f;
            if (fresh)
            {
                fresh = false;
                for (int k = 0; k < 4; ++k) toneA1[k] = toneA2[k] = toneT[k];
                for (auto* t : { &tcNow, &tcTo }) setTone (*t, lcT, toneT[1], prT, toneT[3]);
                mxNow = mx; gainNow = outT;
            }
            const double rt = retune->get();
            const double glideK = rt <= 0.0 ? 1.0 : 1.0 - std::exp (-(double) chunk / (rt * 0.001 * sampleRate));
            computeKeyScale();                  // tonalita'/scala aggiornate anche durante le pause

            // il conto dei 16 campioni continua tra un blocco e l'altro: stesso risultato con qualunque buffer
            for (int i0 = 0, i1 = 0; i0 < n; i0 = i1)
            {
                const bool newChunk = chunkLeft == 0;
                if (newChunk) { chunkLeft = chunk; toneTick (lcT, prT); }
                i1 = jmin (n, i0 + chunkLeft);
                chunkLeft -= i1 - i0;
                // glide delle note e incrementi degli oscillatori (ogni 16 campioni)
                int live = 0;
                for (int s = 0; newChunk && s < maxNotes; ++s)
                {
                    if (slotAmpT[s] <= 0.0f && slotAmp[s] < 1.0e-4f) { slotAmp[s] = 0.0f; slotLive[s] = false; continue; }
                    slotLive[s] = true;
                    if (slotAmpT[s] > 0.0f) ++live;
                    slotCur[s] += (slotTgt[s] - slotCur[s]) * glideK;
                    const float base = (float) jmin (0.45, 440.0 * std::exp2 ((slotCur[s] - 69.0) / 12.0) / sampleRate);
                    for (int j = 0; j < nv; ++j) inc[s][j] = jmin (0.45f, base * vRatio[j]);
                    subInc[s] = 0.5f * base;
                }
                if (newChunk) carNorm = 1.0f / std::sqrt (jmax (1.0f, (float) live * (vGainSq + (wv == 3 ? 0.25f : 0.0f))));

                for (int i = i0; i < i1; ++i)
                {
                    float x[2];
                    x[0] = b.getSample (0, i);
                    x[1] = np == 2 ? b.getSample (1, i) : x[0];
                    for (auto& v : x) if (! std::isfinite (v)) v = 0.0f;   // un NaN in ingresso non deve bloccare i filtri
                    const float m = np == 1 ? x[0] : 0.5f * (x[0] + x[1]);

                    // --- rilevatore d'intonazione ---
                    float lp = lpB.process (lpA.process (m));
                    if (! std::isfinite (lp)) { lpA.reset(); lpB.reset(); lp = 0.0f; }
                    if (++decCount >= dec) { decCount = 0; dRing[(size_t) (dW & ringMask)] = lp; ++dW; }
                    if (++hopCount >= hop) { hopCount = 0; analyse(); }
                    vSm += (vTarget - vSm) * vC;

                    // --- portante interna ---
                    float cl = 0.0f, cr = 0.0f;
                    for (int s = 0; s < maxNotes; ++s)
                    {
                        if (! slotLive[s]) continue;
                        slotAmp[s] += (slotAmpT[s] - slotAmp[s]) * ampC;
                        float sl = 0.0f, sr = 0.0f;
                        for (int j = 0; j < nv; ++j)
                        {
                            float t = ph[s][j];
                            const float dt = inc[s][j];
                            const float v = wv == 2 ? square (t, dt) : saw (t, dt);
                            t += dt; if (t >= 1.0f) t -= 1.0f;
                            ph[s][j] = t;
                            sl += v * panL[s][j]; sr += v * panR[s][j];
                        }
                        if (wv == 3)
                        {
                            // Mix: quadra un'ottava sotto, al centro
                            float t = subPh[s];
                            const float v = 0.5f * square (t, subInc[s]);
                            t += subInc[s]; if (t >= 1.0f) t -= 1.0f;
                            subPh[s] = t;
                            sl += v; sr += v;
                        }
                        cl += slotAmp[s] * sl; cr += slotAmp[s] * sr;
                    }
                    normS += (carNorm - normS) * ampC;
                    cl *= normS; cr *= normS;
                    // rumore: poco sulle parti intonate, di piu' sulle consonanti (intelligibilita')
                    const float nz = nAmt * (0.12f + 0.88f * (1.0f - vSm));
                    const float n0 = nz * rnd();
                    cl += n0;
                    if (np == 2) cr += wid > 0.01f ? nz * rnd() : n0;   // larghezza 0: tutto al centro, anche il rumore

                    // --- banco di filtri ---
                    float wl = 0.0f, wr = 0.0f;
                    runBank (bank[curBank], m, cl, cr, np == 2, wl, wr);
                    if (swapPos >= 0)
                    {
                        // numero di bande cambiato: il banco nuovo prima si assesta in silenzio, poi sfuma nel vecchio
                        float nl = 0.0f, nr = 0.0f;
                        runBank (bank[1 - curBank], m, cl, cr, np == 2, nl, nr);
                        if (++swapPos > swapWarm)
                        {
                            const float t = jmin (1.0f, (float) (swapPos - swapWarm) / (float) swapFade), w = t * t * (3.0f - 2.0f * t);
                            wl += w * (nl - wl); wr += w * (nr - wr);
                            if (t >= 1.0f)
                            {
                                curBank = 1 - curBank; swapPos = -1;
                                // intanto le bande possono essere cambiate ancora
                                setBands (jlimit (12, maxBands, roundToInt (bands->get())), formant->get());
                            }
                        }
                    }

                    // compensazione di livello complessiva (lenta): l'effetto esce al livello della voce
                    pIn += (m * m - pIn) * pC;
                    pOut += ((np == 1 ? wl * wl : 0.5f * (wl * wl + wr * wr)) - pOut) * pC;
                    agc += (agcT - agc) * agcC;
                    gainNow += (outT - gainNow) * gC;
                    mxNow = std::abs (mx - mxNow) < 1.0e-6f ? mx : mxNow + (mx - mxNow) * gC;
                    if (toneMoving) tcNow.add (tcD);

                    // sibilanti dalla voce originale solo quando sono davvero sibilanti (energia acuta dominante):
                    // su una voce graffiata non intonata passava la grana grezza della voce
                    {
                        const float hm = sibDet.process (m);
                        sibHi += (hm * hm - sibHi) * pC2; sibLo += (m * m - sibLo) * pC2;
                    }
                    const float sGate = jlimit (0.0f, 1.0f, (sibHi / (sibLo + 1.0e-12f) - 0.25f) * 2.5f);
                    const float uv = sib * (1.0f - vSm) * sGate;
                    for (int c = 0; c < np; ++c)
                    {
                        const float h = hpB[(size_t) c].process (hpA[(size_t) c].process (x[c]));
                        float wet = (c == 0 ? wl : wr) * agc;
                        if (tcNow.lcW > 0.0f)
                        {
                            const float y = eqB[c].process (eqA[c].process (wet, tcNow.a), tcNow.b);
                            wet = tcNow.lcW >= 1.0f ? y : wet + tcNow.lcW * (y - wet);
                        }
                        if (tcNow.prW > 0.0f)
                        {
                            const float y = eqS[c].process (wet, tcNow.s);
                            wet = tcNow.prW >= 1.0f ? y : wet + tcNow.prW * (y - wet);
                        }
                        wet += h * uv;
                        b.setSample (c, i, safeClip ((x[c] * (1.0f - mxNow) + wet * mxNow) * gainNow));
                    }
                }
                if (chunkLeft == 0 && toneMoving) tcNow = tcTo;
                if (chunkLeft == 0 && pIn > 1.0e-6f && pOut > 1.0e-10f) agcT = jlimit (0.5f, 4.0f, std::sqrt (pIn / pOut));
            }
            for (int c = 2; c < b.getNumChannels(); ++c) b.clear (c, 0, n);

            for (int k = 0; k < maxBands; ++k)
                bandLevels[(size_t) k].store (k < bank[curBank].nb && bank[curBank].on[k] ? bank[curBank].env[k] : 0.0f, std::memory_order_relaxed);
            voicing.store (vSm, std::memory_order_relaxed);
        }

        bool readAudition (const XmlElement&) override { return false; }
        void writeAudition (XmlElement&) override {}
        AudioProcessorEditor* createEditor() override;

        AudioParameterChoice *key = nullptr, *scale = nullptr, *harmony = nullptr, *wave = nullptr;
        AudioParameterFloat *octave = nullptr, *retune = nullptr, *detune = nullptr, *voices = nullptr, *bands = nullptr,
                            *formant = nullptr, *attack = nullptr, *release = nullptr, *sibilance = nullptr, *noise = nullptr,
                            *width = nullptr, *mix = nullptr, *outGain = nullptr, *lowCut = nullptr, *presence = nullptr, *chordHold = nullptr;
    private:
        int program = 0, chordMask = 0, pendMel = -1;
        bool haveChord = false;
        double pendTime = 0.0;
    public:

    private:
        struct Biquad
        {
            float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            void set (double nb0, double nb1, double nb2, double a0, double na1, double na2)
            {
                b0 = (float) (nb0 / a0); b1 = (float) (nb1 / a0); b2 = (float) (nb2 / a0); a1 = (float) (na1 / a0); a2 = (float) (na2 / a0);
            }
            void setLowPass (double sr, double f, double q)
            {
                const double w0 = MathConstants<double>::twoPi * f / sr, al = std::sin (w0) / (2.0 * q), cw = std::cos (w0);
                set ((1.0 - cw) * 0.5, 1.0 - cw, (1.0 - cw) * 0.5, 1.0 + al, -2.0 * cw, 1.0 - al);
            }
            void setHighPass (double sr, double f, double q)
            {
                const double w0 = MathConstants<double>::twoPi * f / sr, al = std::sin (w0) / (2.0 * q), cw = std::cos (w0);
                set ((1.0 + cw) * 0.5, -(1.0 + cw), (1.0 + cw) * 0.5, 1.0 + al, -2.0 * cw, 1.0 - al);
            }
            /** Passabanda a guadagno unitario al centro. */
            void setBandPass (double sr, double f, double q)
            {
                const double w0 = MathConstants<double>::twoPi * f / sr, al = std::sin (w0) / (2.0 * q), cw = std::cos (w0);
                set (al, 0.0, -al, 1.0 + al, -2.0 * cw, 1.0 - al);
            }
            /** Campana (RBJ), guadagno in dB. */
            void setPeak (double sr, double f, double q, double db)
            {
                const double A = std::pow (10.0, db / 40.0), w0 = MathConstants<double>::twoPi * f / sr, al = std::sin (w0) / (2.0 * q), cw = std::cos (w0);
                set (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
            }
            /** Mensola alta (RBJ, pendenza 1), guadagno in dB. */
            void setHighShelf (double sr, double f, double db)
            {
                const double A = std::pow (10.0, db / 40.0), w0 = MathConstants<double>::twoPi * f / sr, cw = std::cos (w0);
                const double al = std::sin (w0) / 2.0 * std::sqrt (2.0), sA = 2.0 * std::sqrt (A) * al;
                set (A * ((A + 1) + (A - 1) * cw + sA), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sA),
                     (A + 1) - (A - 1) * cw + sA, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sA);
            }
            void reset() { z1 = z2 = 0.0f; }
            /** Come process (x), con i coefficienti di un altro filtro (quelli che scivolano). */
            inline float process (float x, const Biquad& c)
            {
                const float y = c.b0 * x + z1;
                z1 = c.b1 * x - c.a1 * y + z2;
                z2 = c.b2 * x - c.a2 * y;
                return y;
            }
            inline float process (float x)
            {
                const float y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                return y;
            }
        };

        static inline float blep (float t, float dt)
        {
            if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
            if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
            return 0.0f;
        }
        static inline float saw (float t, float dt) { return 2.0f * t - 1.0f - blep (t, dt); }
        static inline float square (float t, float dt)
        {
            float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
            return (t < 0.5f ? 1.0f : -1.0f) + blep (t, dt) - blep (t2, dt);
        }
        inline float rnd() noexcept
        {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return (float) (int32) rng * 4.656613e-10f;
        }

        // ---------------------------------------------------------------------------------------------------
        // timbro (taglio bassi e presenza): coefficienti e quota di inserimento, che scivolano insieme
        struct Tone
        {
            Biquad a, b, s;
            float lcW = 0.0f, prW = 0.0f;
            template <typename F> void each (const Tone& o, F&& f)
            {
                for (auto p : { std::pair<Biquad*, const Biquad*> { &a, &o.a }, { &b, &o.b }, { &s, &o.s } })
                { f (p.first->b0, p.second->b0); f (p.first->b1, p.second->b1); f (p.first->b2, p.second->b2); f (p.first->a1, p.second->a1); f (p.first->a2, p.second->a2); }
                f (lcW, o.lcW); f (prW, o.prW);
            }
            void add (const Tone& d) { each (d, [] (float& x, float y) { x += y; }); }
        };
        void setTone (Tone& t, float lc, float lcW, float pr, float prW)
        {
            t.a.setHighPass (sampleRate, lc, 0.5412); t.b.setHighPass (sampleRate, lc, 1.3066);
            t.s.setPeak (sampleRate, 2200.0, 0.6, pr);
            t.lcW = lcW; t.prW = prW;
        }
        /** Ogni 16 campioni: porta il timbro verso i valori scelti (due poli in serie, ~10 ms, senza spigoli). */
        void toneTick (float lc, float pr)
        {
            static const float eps[4] = { 7.0e-4f, 1.0e-4f, 2.0e-3f, 1.0e-4f };
            bool any = false, done = true;
            for (int k = 0; k < 4; ++k) any = any || toneA1[k] != toneT[k] || toneA2[k] != toneT[k];
            toneMoving = any;
            if (! any) return;
            const float kT = (float) (1.0 - std::exp (-(double) chunk / (0.005 * sampleRate)));
            for (int k = 0; k < 4; ++k)
            {
                toneA1[k] += (toneT[k] - toneA1[k]) * kT; toneA2[k] += (toneA1[k] - toneA2[k]) * kT;
                if (std::abs (toneA1[k] - toneT[k]) < eps[k] && std::abs (toneA2[k] - toneT[k]) < eps[k]) toneA1[k] = toneA2[k] = toneT[k];
                else done = false;
            }
            setTone (tcTo, done ? lc : std::exp (toneA2[0]), toneA2[1], done ? pr : toneA2[2], toneA2[3]);
            // filtro che rientra: parte pulito, la dissolvenza copre l'avvio
            for (int c = 0; c < 2; ++c)
            {
                if (tcNow.lcW <= 0.0f && tcTo.lcW > 0.0f) { eqA[c].reset(); eqB[c].reset(); }
                if (tcNow.prW <= 0.0f && tcTo.prW > 0.0f) eqS[c].reset();
            }
            tcD = tcTo;
            tcD.each (tcNow, [] (float& x, float y) { x = (x - y) / (float) chunk; });
        }

        /** Un banco completo: analisi della voce, portante e inviluppi. Ce ne sono due per cambiare il numero di bande senza buchi. */
        struct Bank
        {
            std::array<Biquad, maxBands> modA, modB;
            std::array<std::array<Biquad, maxBands>, 2> carA, carB;
            double fc[maxBands] {};
            bool on[maxBands] {};
            float env[maxBands] {}, env1[maxBands] {}, ce[2][maxBands] {}, atkC[maxBands] {}, relC[maxBands] {}, ceC[maxBands] {}, smC[maxBands] {};
            int nb = 0;
        };

        static inline void runBank (Bank& q, float m, float cl, float cr, bool stereo, float& wl, float& wr) noexcept
        {
            const float invCap = 1.0f / 8.0f;   // guadagno massimo di una banda della portante: +18 dB
            for (int k = 0; k < q.nb; ++k)
            {
                if (! q.on[k]) continue;
                const float a = std::abs (q.modB[(size_t) k].process (q.modA[(size_t) k].process (m)));
                float& e1 = q.env1[k];
                e1 = a > e1 ? a + q.atkC[k] * (e1 - a) : a + q.relC[k] * (e1 - a);
                // secondo stadio: toglie l'ondulazione del raddrizzamento (a 2x la frequenza della banda), che
                // modulava la portante e la faceva gracchiare
                float& e = q.env[k];
                e = e1 + q.smC[k] * (e - e1);
                const float yl = q.carB[0][(size_t) k].process (q.carA[0][(size_t) k].process (cl));
                float& c0 = q.ce[0][k];
                c0 = std::abs (yl) + q.ceC[k] * (c0 - std::abs (yl));
                // compensazione per banda: la portante viene "sbiancata", resta l'inviluppo della voce
                wl += yl * e / jmax (c0, e * invCap + 1.0e-9f);
                if (stereo)
                {
                    const float yr = q.carB[1][(size_t) k].process (q.carA[1][(size_t) k].process (cr));
                    float& c1 = q.ce[1][k];
                    c1 = std::abs (yr) + q.ceC[k] * (c1 - std::abs (yr));
                    wr += yr * e / jmax (c1, e * invCap + 1.0e-9f);
                }
            }
        }

        /** Nuovo numero di bande o nuova Formante. Il numero cambia sul banco di riserva (un cambio alla volta). */
        void setBands (int nb, float fmt)
        {
            if (nb != curBands && swapPos < 0)
            {
                Bank& q = bank[curBands < 0 ? curBank : 1 - curBank];
                q = Bank {};
                if (curBands >= 0) swapPos = 0;
                tuneBank (q, nb, fmt);
                for (int k = 0; k < maxBands; ++k) bandHz[(size_t) k].store (k < nb ? (float) q.fc[k] : 0.0f);
                activeBands.store (nb);
                curBands = nb;
            }
            if (fmt != curFormant)
            {
                tuneBank (bank[curBank], bank[curBank].nb, fmt);
                if (swapPos >= 0) tuneBank (bank[1 - curBank], bank[1 - curBank].nb, fmt);
            }
            curFormant = fmt;
            updateEnvelopes (attack->get(), release->get());
        }

        /** Bande logaritmiche tra 80 Hz e 12 kHz; la portante usa le stesse spostate dalla Formante. */
        void tuneBank (Bank& b, int nb, float fmt)
        {
            const double fLo = 80.0, fHi = jmin (12000.0, 0.45 * sampleRate);
            const double r = std::pow (fHi / fLo, 1.0 / (nb - 1));
            // Q della banda (-3 dB sui bordi), ridotto per le due sezioni in cascata (che la restringono)
            const double q = std::sqrt (r) / (r - 1.0) * 0.7;
            const double sh = std::exp2 ((double) fmt / 12.0);
            b.nb = nb;
            for (int k = 0; k < maxBands; ++k)
            {
                if (k >= nb) { b.on[k] = false; continue; }
                const double fc = fLo * std::pow (r, (double) k);
                b.fc[k] = fc;
                b.modA[(size_t) k].setBandPass (sampleRate, fc, q); b.modB[(size_t) k].setBandPass (sampleRate, fc, q);
                const double fcc = fc * sh;
                b.on[k] = fcc > 25.0 && fcc < 0.46 * sampleRate;
                if (b.on[k])
                    for (int c = 0; c < 2; ++c)
                    {
                        b.carA[(size_t) c][(size_t) k].setBandPass (sampleRate, fcc, q);
                        b.carB[(size_t) c][(size_t) k].setBandPass (sampleRate, fcc, q);
                    }
            }
        }

        /** Attacco/rilascio degli inviluppi: mai piu' rapidi di mezzo periodo (attacco) e due periodi (rilascio)
            della banda, cosi' le bande gravi non tremolano. */
        void updateEnvelopes (float atkMs, float relMs)
        {
            for (auto& b : bank)
                for (int k = 0; k < b.nb; ++k)
                {
                    const double fc = b.fc[k];
                    const double a = jmax ((double) atkMs, 500.0 / fc), rl = jmax ((double) relMs, 2000.0 / fc), cm = jmax (10.0, 3000.0 / fc);
                    b.atkC[k] = (float) std::exp (-1.0 / (a * 0.001 * sampleRate));
                    b.relC[k] = (float) std::exp (-1.0 / (rl * 0.001 * sampleRate));
                    b.ceC[k]  = (float) std::exp (-1.0 / (cm * 0.001 * sampleRate));
                    b.smC[k]  = (float) std::exp (-1.0 / (jmax (0.6, 600.0 / fc) * 0.001 * sampleRate));
                }
            curAtk = atkMs; curRel = relMs;
        }

        /** Detune, peso e posizione stereo di ogni voce di ogni nota. */
        void updateVoices (int nv, float det, float wid, int wv, int np)
        {
            // posizione delle note nello stereo: melodia al centro, le altre alternate ai lati
            static const float notePos[maxNotes] = { 0.0f, -0.7f, 0.7f, -0.35f, 0.35f, -1.0f, 1.0f, 0.0f };
            const float maxCents = 60.0f * std::pow (det, 1.5f);
            vGainSq = 0.0f;
            for (int j = 0; j < nv; ++j)
            {
                const float p = nv > 1 ? 2.0f * (float) j / (float) (nv - 1) - 1.0f : 0.0f;
                vPos[j] = p;
                vRatio[j] = std::exp2 (p * maxCents / 1200.0f);
                vGain[j] = 1.0f - 0.3f * std::abs (p);
                vGainSq += vGain[j] * vGain[j];
            }
            for (int s = 0; s < maxNotes; ++s)
                for (int j = 0; j < nv; ++j)
                {
                    float l = vGain[j], r = vGain[j];
                    if (np == 2)
                    {
                        const float pan = jlimit (-1.0f, 1.0f, wid * (0.6f * notePos[s] + 0.8f * vPos[j]));
                        const float th = (pan + 1.0f) * MathConstants<float>::pi * 0.25f;
                        l *= std::sqrt (2.0f) * std::cos (th); r *= std::sqrt (2.0f) * std::sin (th);
                    }
                    panL[s][j] = l; panR[s][j] = r;
                }
            curNv = nv; curDet = det; curWid = wid; curWave = wv; curNp = np;
        }

        // ---------------------------------------------------------------------------------------------------
        /** Tonalita' e scala in uso (con "Auto" dalla stima), e maschere assolute (bit 0 = C) di melodia e accordi. */
        void computeKeyScale()
        {
            const int us = scale->getIndex();
            int k, s;
            bool minor;
            if (false)   // modalita' automatica tolta: la tonalita' si sceglie sempre dal menu
            {
                const bool g = keyKnown || haveGuess;
                const int tonic = g ? autoKey : 0;
                minor = g ? autoMinor : (us == 1 || us == 4 || us == 5);
                k = tonic;
                switch (us)
                {
                    case 0: case 1: s = minor ? 1 : 0; break;
                    case 3: case 4: s = minor ? 4 : 3; break;
                    case 5:         s = 5; if (! minor) k = (tonic + 9) % 12; minor = true; break;   // blues sulla relativa minore
                    default:        s = 2; break;
                }
            }
            else
            {
                k = key->getIndex(); s = us;
                minor = s == 1 || s == 4 || s == 5;
            }
            melMask = absMask (relMask (s), k);
            // gli accordi usano sempre la scala diatonica "madre" (maggiore o minore naturale)
            harmMask = absMask (PitchCorrector::scaleMask (minor ? 2 : 1), k);
            harmMinor = minor;
            effectiveKey.store (k); effectiveScale.store (s);
            keyDetected.store (keyKnown);
        }

        /** Ogni 128 campioni (a 48 kHz): YIN sul segnale decimato (finestra ~21 ms). */
        void analyse()
        {
            const double dt = (double) hop / sampleRate;
            const int tauMin = jmax (2, (int) std::floor (fsD / 1000.0));
            const int tauMax = jmin ((int) dif.size() - 2, (int) std::ceil (fsD / 65.0));
            const int W = jmin ((int) yinBuf.size() - tauMax - 1, jmax (tauMax, (int) std::round (0.0213 * fsD)));
            const int N = W + tauMax;
            if (dW < N) { noVoice (dt); return; }
            double energy = 0.0;
            for (int k = 0; k < N; ++k) yinBuf[(size_t) k] = dRing[(size_t) ((dW - N + k) & ringMask)];
            for (int j = N - W; j < N; ++j) energy += (double) yinBuf[(size_t) j] * yinBuf[(size_t) j];
            // sotto circa -60 dBFS (dopo il filtro) non si cerca la voce
            if (energy / W < 1.0e-6) { noVoice (dt); return; }

            const float* x = yinBuf.data();
            double run = 0.0;
            dif[0] = 1.0;
            for (int tau = 1; tau <= tauMax; ++tau)
            {
                float d = 0.0f;
                for (int j = N - W; j < N; ++j) { const float e = x[j] - x[j - tau]; d += e * e; }
                run += d;
                dif[(size_t) tau] = run > 0.0 ? (double) d * tau / run : 1.0;
            }
            int found = -1, bestT = -1;
            double bestV = 1.0e30;
            for (int tau = tauMin; tau <= tauMax; ++tau)
            {
                const double v = dif[(size_t) tau];
                if (v < bestV) { bestV = v; bestT = tau; }
                if (v < 0.15)
                {
                    while (tau + 1 <= tauMax && dif[(size_t) tau + 1] < dif[(size_t) tau]) ++tau;
                    found = tau;
                    break;
                }
            }
            bool rough = false;
            if (found < 0)
            {
                // voce graffiata/ruvida: periodicita' debole ma sulla nota appena seguita. Si continua a seguirla
                // (accendere e spegnere le note a ogni analisi era il gracchio sulle note sporche)
                rough = bestT > 0 && bestV <= 0.5 && haveNote && unvoicedTime < 0.06
                        && std::abs (69.0 + 12.0 * std::log2 (fsD / bestT / 440.0) - lastNote) < 1.5;
                if (bestT < 0 || (bestV > 0.3 && ! rough)) { noVoice (dt); return; }
                found = bestT;
            }
            double conf = jlimit (0.0, 1.0, 1.0 - dif[(size_t) found]);
            if (rough) conf = jmax (conf, 0.8);   // voce sporca ma intonata: resta "voce", non diventa rumore
            double tauF = (double) found;
            if (found > tauMin && found < tauMax)
            {
                const double a = dif[(size_t) found - 1], c = dif[(size_t) found], e = dif[(size_t) found + 1], den = a - 2.0 * c + e;
                if (den > 1.0e-12) tauF += jlimit (-0.5, 0.5, 0.5 * (a - e) / den);
            }
            double note = 69.0 + 12.0 * std::log2 (fsD / tauF / 440.0);

            // un salto oltre 0,7 semitoni vale solo se confermato dall'analisi seguente (errori d'ottava isolati)
            if (haveNote && std::abs (note - lastNote) > 0.7)
            {
                if (jumpCount > 0 && std::abs (note - jumpNote) < 0.4) ++jumpCount;
                else { jumpCount = 1; jumpNote = note; }
                if (jumpCount < 2) note = lastNote;
                else jumpCount = 0;
            }
            else jumpCount = 0;
            lastNote = note; haveNote = true;
            onVoice (note, conf, dt);
        }

        void noVoice (double dt)
        {
            vTarget = 0.0f;
            unvoicedTime += dt;
            jumpCount = 0;
            // pausa vera: la frase seguente riparte senza glide dalle note vecchie
            if (unvoicedTime > 0.12) { haveNote = false; phraseBreak = true; }
            detectedNote.store (-1.0f, std::memory_order_relaxed);
            meterA = -1.0f;
            decayHistogram (dt);
        }

        void decayHistogram (double dt)
        {
            const double k = std::exp (-dt / 12.0);   // memoria di circa 12 s
            for (auto& h : hist) h *= k;
            keyTimer += dt;
            if (keyTimer >= 0.25) { keyTimer = 0.0; evalKey(); }
        }

        void onVoice (double note, double conf, double dt)
        {
            unvoicedTime = 0.0;
            vTarget = (float) jlimit (0.0, 1.0, (conf - 0.6) / 0.25);
            detectedNote.store ((float) note, std::memory_order_relaxed);
            meterA = (float) note;

            // istogramma delle note cantate (pesato per durata e sicurezza; le note ferme contano di piu')
            decayHistogram (dt);
            const int r = (int) std::round (note);
            hist[((r % 12) + 12) % 12] += dt * conf * (std::abs (note - r) < 0.35 ? 1.0 : 0.3);
            computeKeyScale();

            // nota della scala piu' vicina, con isteresi (niente sfarfallio sul confine tra due note)
            int cand = r;
            for (int d = 0; d <= 6; ++d)
            {
                const int lo = (int) std::floor (note) - d, hi = (int) std::ceil (note) + d;
                const bool al = inMask (melMask, lo), ah = inMask (melMask, hi);
                if (al || ah) { cand = al && ah ? (note - lo <= hi - note ? lo : hi) : al ? lo : hi; break; }
            }
            if (melody < 0 || phraseBreak || ! inMask (melMask, melody) || std::abs (note - cand) + 0.25 < std::abs (note - melody))
                melody = cand;
            melodyNote.store (melody, std::memory_order_relaxed);
            meterC = (float) melody;

            // Tieni accordo: finche' la melodia resta su una nota dell'accordo, l'accordo non cambia (righe ferme come un pad
            // suonato su una tastiera); una nota fuori accordo lo cambia solo se dura almeno il tempo scelto
            const double holdS = chordHold->get() * 0.001;
            if (holdS > 0.0 && haveChord && ! phraseBreak)
            {
                if (((chordMask >> (((melody % 12) + 12) % 12)) & 1) != 0) { pendMel = -1; return; }
                if (melody != pendMel) { pendMel = melody; pendTime = 0.0; }
                pendTime += dt;
                if (pendTime < holdS) return;
            }
            pendMel = -1;

            int nts[maxNotes];
            const int cnt = buildChord (melody, harmony->getIndex(), harmMask, nts, effectiveKey.load(), harmMinor);
            const int oct = 12 * roundToInt (octave->get());
            chordMask = 0;
            for (int s = 0; s < cnt; ++s) chordMask |= 1 << (((nts[s] % 12) + 12) % 12);
            haveChord = cnt > 0;
            for (int s = 0; s < maxNotes; ++s)
            {
                if (s < cnt)
                {
                    const int t = jlimit (0, 127, nts[s] + oct);
                    const bool silent = slotAmpT[s] <= 0.0f && slotAmp[s] < 0.01f;
                    slotTgt[s] = (double) t;
                    if (silent || phraseBreak) slotCur[s] = (double) t;   // nota che entra o frase nuova: nessun glide
                    slotAmpT[s] = 1.0f;
                    chordNotes[(size_t) s].store (t, std::memory_order_relaxed);
                }
                else
                {
                    slotAmpT[s] = 0.0f;
                    chordNotes[(size_t) s].store (-1, std::memory_order_relaxed);
                }
            }
            phraseBreak = false;
        }

        /** Accordo attorno alla melodia (la melodia e' sempre la prima nota). */
        static int buildChord (int mel, int mode, int hm, int* out, int tonic = -1, bool minor = false)
        {
            auto st = [hm] (int nt, int k) { return stepScale (nt, k, hm); };
            int c = 0;
            out[c++] = mel;
            switch (mode)
            {
                case 1: out[c++] = mel - 12; break;
                case 2: out[c++] = mel - 7; out[c++] = mel - 12; break;                     // quinta giusta (power chord)
                case 3: out[c++] = st (mel, 2); break;
                case 4: out[c++] = st (mel, -2); out[c++] = st (mel, -4); break;            // terza e quinta sotto
                case 5: { const int root = st (mel, -4);
                          out[c++] = st (mel, -2); out[c++] = root; out[c++] = st (mel, 2) - 12; out[c++] = root - 12; } break;
                case 6: { const int root = st (mel, -4);
                          out[c++] = root; out[c++] = st (mel, -2) - 12; out[c++] = mel - 12; out[c++] = root - 12; } break;
                // Ampio (misurato sugli stem di Stan SB): melodia in cima, accordo aperto su quasi tre ottave
                // (quinta sotto, terza un'ottava sotto, fondamentale un'ottava sotto)
                case 7:
                {
                    // accordi della canzone, come un tastierista: la triade della tonalita' che contiene la melodia
                    // (preferendo i gradi piu' usati: I, vi, IV, V...), basso sulla fondamentale nell'ottava 2,
                    // quinta, ottava, terza, quinta e settima sopra; la melodia la canta gia' la voce
                    if (tonic < 0) break;
                    static const double wMaj[7] = { 1.0, 0.6, 0.5, 0.85, 0.8, 0.9, 0.1 };
                    static const double wMin[7] = { 1.0, 0.1, 0.75, 0.8, 0.6, 0.9, 0.8 };
                    const int mpc = ((mel % 12) + 12) % 12;
                    int bestRoot = -1; double bestW = -1.0;
                    int deg = 0;
                    for (int pc = 0; pc < 12 && deg < 7; ++pc)
                    {
                        const int rpc = (tonic + pc) % 12;
                        if (! inMask (hm, rpc)) continue;
                        const int r0 = 48 + rpc, t3 = st (r0, 2), t5 = st (r0, 4);
                        const bool has = rpc == mpc || ((t3 % 12) == mpc) || ((t5 % 12) == mpc);
                        const double wgt = (minor ? wMin : wMaj)[deg] * (rpc == mpc ? 1.0 : 0.97);
                        if (has && wgt > bestW) { bestW = wgt; bestRoot = rpc; }
                        ++deg;
                    }
                    if (bestRoot < 0) bestRoot = tonic;   // nota fuori scala: accordo di tonica
                    c = 0;
                    const int b = 36 + bestRoot;          // basso tra C2 e B2
                    out[c++] = b; out[c++] = st (b, 4); out[c++] = b + 12;
                    out[c++] = st (b + 12, 2); out[c++] = st (b + 12, 4); out[c++] = st (b + 12, 6);
                } break;
                default: break;
            }
            for (int i = 0; i < c; ++i) out[i] = jlimit (12, 115, out[i]);
            return c;
        }

        /** Stima della tonalita' (Krumhansl-Kessler, correlazione con le 24 tonalita'); cambia solo se la nuova
            e' chiaramente migliore per almeno 1 s. */
        void evalKey()
        {
            static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
            static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
            double tot = 0.0;
            for (auto h : hist) tot += h;
            if (tot < 0.3) return;   // una prima stima dopo 0,3 s di voce intonata, confermata dopo 1,5 s
            const double mx = tot / 12.0;
            double sxx = 0.0;
            for (auto h : hist) sxx += (h - mx) * (h - mx);
            if (sxx <= 1.0e-12) return;
            double sc[24];
            int best = 0;
            for (int mode = 0; mode < 2; ++mode)
            {
                const double* p = mode == 0 ? maj : mnr;
                double my = 0.0; for (int k = 0; k < 12; ++k) my += p[k]; my /= 12.0;
                double syy = 0.0; for (int k = 0; k < 12; ++k) syy += (p[k] - my) * (p[k] - my);
                for (int t = 0; t < 12; ++t)
                {
                    double sxy = 0.0;
                    for (int k = 0; k < 12; ++k) sxy += (hist[k] - mx) * (p[(k - t + 12) % 12] - my);
                    const int idx = t + 12 * mode;
                    sc[idx] = sxy / std::sqrt (sxx * syy);
                    if (sc[idx] > sc[best]) best = idx;
                }
            }
            const int cur = autoKey + (autoMinor ? 12 : 0);
            if (! keyKnown) { autoKey = best % 12; autoMinor = best >= 12; haveGuess = true; keyKnown = tot >= 1.5; return; }
            if (best != cur && sc[best] > sc[cur] + 0.04)
            {
                if (best == pendKey) ++pendCount; else { pendKey = best; pendCount = 1; }
                if (pendCount >= 4) { autoKey = best % 12; autoMinor = best >= 12; pendKey = -1; pendCount = 0; }
            }
            else { pendKey = -1; pendCount = 0; }
        }

        // ---------------------------------------------------------------------------------------------------
        static constexpr int chunk = 16;
        static constexpr int ringMask = 1023;
        bool prepared = false;
        Biquad eqA[2], eqB[2], eqS[2];   // timbro dell'effetto (taglio bassi + presenza): stati, coefficienti in tcNow
        Tone tcNow, tcTo, tcD;           // coefficienti in uso, obiettivo del passo, incremento per campione
        float toneT[4] {}, toneA1[4] {}, toneA2[4] {};   // log Hz, taglio inserito, dB di presenza, presenza inserita
        bool toneMoving = false, fresh = true;
        float mxNow = 0.0f;
        int chunkLeft = 0;
        double sampleRate = 48000.0, fsD = 8000.0;
        uint32 rng = 0x9e3779b9u;

        // rilevatore
        Biquad lpA, lpB;
        std::array<float, 1024> dRing {};
        std::array<float, 1024> yinBuf {};
        std::array<double, 512> dif {};
        int64 dW = 0;
        int dec = 6, decCount = 0, hop = 128, hopCount = 0;
        double unvoicedTime = 1.0, lastNote = 0.0, jumpNote = 0.0;
        bool haveNote = false, phraseBreak = true;
        int jumpCount = 0, melody = -1;
        float vSm = 0.0f, vTarget = 0.0f;

        // tonalita'
        double hist[12] {};
        double keyTimer = 0.0;
        bool keyKnown = false, autoMinor = false, haveGuess = false, harmMinor = false;
        int autoKey = 0, pendKey = -1, pendCount = 0;
        int melMask = 0xfff, harmMask = 0xab5;

        // portante
        double slotCur[maxNotes] {}, slotTgt[maxNotes] {};
        float slotAmp[maxNotes] {}, slotAmpT[maxNotes] {};
        bool slotLive[maxNotes] {};
        float ph[maxNotes][maxVoices] {}, inc[maxNotes][maxVoices] {}, panL[maxNotes][maxVoices] {}, panR[maxNotes][maxVoices] {};
        float subPh[maxNotes] {}, subInc[maxNotes] {};
        float vRatio[maxVoices] {}, vGain[maxVoices] {}, vPos[maxVoices] {};
        float vGainSq = 1.0f, carNorm = 1.0f, normS = 1.0f;
        int curNv = -1, curWave = -1, curNp = -1;
        float curDet = -1.0f, curWid = -1.0f;

        // banco di filtri
        Bank bank[2];
        int curBank = 0, swapPos = -1, swapWarm = 1, swapFade = 1;   // swapPos >= 0: passaggio al banco di riserva in corso
        float sibHi = 0.0f, sibLo = 0.0f, pC2 = 0.002f;
        Biquad sibDet;   // energia sopra 5 kHz / totale della voce: le sibilanti vere
        int curBands = -1;
        float curFormant = 0.0f, curAtk = -1.0f, curRel = -1.0f;

        // uscita
        std::array<Biquad, 2> hpA, hpB;
        float agc = 1.0f, agcT = 1.0f, pIn = 0.0f, pOut = 0.0f, gainNow = 1.0f;
        float vC = 0.01f, ampC = 0.005f, pC = 1.0e-4f, agcC = 1.0e-4f, gC = 0.002f;
    };
}
