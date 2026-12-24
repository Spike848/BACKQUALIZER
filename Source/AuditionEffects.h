#pragma once

#include <JuceHeader.h>
#include <complex>
#include <map>
#include "LookAndFeel.h"

// motori della riduzione rumore (definiti da CMake quando le librerie sono presenti in ThirdParty/)
#ifndef BQ_HAVE_RNNOISE
 #define BQ_HAVE_RNNOISE 0
#endif
#ifndef BQ_HAVE_DEEPFILTER
 #define BQ_HAVE_DEEPFILTER 0
#endif
#ifndef BQ_DEEPFILTER_DELAY
 #define BQ_DEEPFILTER_DELAY 0
#endif

/*  Effetti compatibili con quelli interni di Adobe Audition (implementazione nostra, nessun codice Adobe):
      - Dinamiche                    {1eee85a7-3087-439e-906d-dc6204330e25}
      - Equalizzatore parametrico    {8edcd326-33de-4a4d-985b-f1bf48ed1427}
      - Compressore a banda singola  {2da3e2bc-5005-481c-bbeb-7689d3169edf}
      - Limitatore rigido            {e0b23f05-f1a7-4ef7-9b50-7ec3e3002058}

    Le impostazioni vengono lette/scritte nello stesso formato che Audition usa dentro i file .sesx:
      Dinamiche / Compressore -> <presetChunkData> binario (float little-endian)
      EQ parametrico / Limitatore -> elenco <parameter index name parameterValue> normalizzati 0..1
*/
namespace AuditionFx
{
    using namespace juce;

    enum class Kind { dynamics, parametricEQ, compressor, hardLimiter, apoEQ, wider, multiband, deesser, denoise, deepener, dynamicBand, pitchCorrector, voiceRestore, autoVocoder, retroColor, lowControl, voiceClean, tonalBalance, dereverb, glitch };
    struct Info { Kind kind; const char* guid; const char* name; bool audition; };

    inline const std::array<Info, 20>& infos()
    {
        // i primi 5 hanno indici fissi (usati altrove); i nuovi vanno sempre in fondo
        static const std::array<Info, 20> list { {
            { Kind::dynamics,     "1eee85a7-3087-439e-906d-dc6204330e25", "Dinamiche", true },
            { Kind::parametricEQ, "8edcd326-33de-4a4d-985b-f1bf48ed1427", "Equalizzatore parametrico", true },
            { Kind::compressor,   "2da3e2bc-5005-481c-bbeb-7689d3169edf", "Compressore a banda singola", true },
            { Kind::hardLimiter,  "e0b23f05-f1a7-4ef7-9b50-7ec3e3002058", "Limitatore rigido", true },
            { Kind::apoEQ,        "bmlive-equalizer-apo", "Equalizer APO", false },
            { Kind::wider,        "bq-stereo-wider", "Allargamento stereo", false },
            { Kind::multiband,    "bq-multiband-compressor", "Compressore multibanda", false },
            { Kind::deesser,      "bq-deesser", "De-esser", false },
            { Kind::denoise,      "bq-noise-reduction", "Riduzione rumore", false },
            { Kind::deepener,     "bq-voice-deepener", "Voce profonda", false },
            { Kind::dynamicBand,  "bq-dynamic-band", "Compressore di banda", false },
            { Kind::pitchCorrector, "bq-pitch-corrector", "Correzione intonazione (autotune)", false },
            { Kind::voiceRestore, "bq-voice-restore", "Restauro voce", false },
            { Kind::autoVocoder,  "bq-auto-vocoder", "Vocoder intelligente", false },
            { Kind::retroColor,   "bq-retro-color", "Colore retro", false },
            { Kind::lowControl,   "bq-low-control", "Controllo bassi", false },
            { Kind::voiceClean,   "bq-voice-clean", "Pulisci voce", false },
            { Kind::tonalBalance, "bq-tonal-balance", "Equilibrio tonale", false },
            { Kind::dereverb,     "bq-voice-dereverb", "Togli riverbero", false },
            { Kind::glitch,       "bq-voice-glitch", "Voce a scatti (glitch)", false } } };
        return list;
    }

    inline const String formatName { "Audition" };
    inline const String idPrefix   { "audition:" };

    inline const Info* findByGuid (const String& guid)
    {
        for (auto& i : infos()) if (guid.trim().equalsIgnoreCase (i.guid)) return &i;
        return nullptr;
    }

    inline PluginDescription describe (const Info& i)
    {
        PluginDescription d;
        d.name = i.name;
        d.descriptiveName = String (i.name) + (i.audition ? " (compatibile Adobe Audition)"
                                              : i.kind == Kind::apoEQ ? " (compatibile Equalizer APO)" : " (effetto integrato)");
        d.pluginFormatName = formatName;
        d.category = "Effetti integrati";
        d.manufacturerName = "BACKQUALIZER";
        d.version = "1.0";
        d.fileOrIdentifier = idPrefix + i.guid;
        d.uniqueId = d.deprecatedUid = String (i.guid).hashCode();
        d.isInstrument = false;
        d.numInputChannels = d.numOutputChannels = 2;
        return d;
    }

    inline Array<PluginDescription> allDescriptions()
    {
        Array<PluginDescription> a;
        for (auto& i : infos()) a.add (describe (i));
        return a;
    }

    inline const Info* findForDescription (const PluginDescription& d)
    {
        if (d.pluginFormatName != formatName) return nullptr;
        return findByGuid (d.fileOrIdentifier.fromFirstOccurrenceOf (idPrefix, false, false));
    }

    //==============================================================================
    // Utilità formato Audition
    //==============================================================================
    inline std::map<int, double> readParams (const XmlElement& comp)
    {
        std::map<int, double> m;
        for (auto* p : comp.getChildWithTagNameIterator ("parameter"))
            m[p->getIntAttribute ("index")] = p->getDoubleAttribute ("parameterValue");
        return m;
    }

    inline MemoryBlock readChunk (const XmlElement& comp)
    {
        MemoryBlock mb;
        if (auto* d = comp.getChildByName ("presetChunkData"))
        {
            MemoryOutputStream mo (mb, false);
            Base64::convertFromBase64 (mo, d->getAllSubText().trim());
        }
        return mb;
    }

    inline void writeChunk (XmlElement& comp, const MemoryBlock& mb)
    {
        comp.createNewChildElement ("presetChunkData")->addTextElement (Base64::toBase64 (mb.getData(), mb.getSize()));
    }

    inline void writeParam (XmlElement& comp, int index, const String& name, double v)
    {
        auto* p = comp.createNewChildElement ("parameter");
        p->setAttribute ("index", index);
        p->setAttribute ("name", name);
        p->setAttribute ("parameterValue", v);
    }

    /** Controllo economico degli stati ricorsivi (una volta per blocco): false se c'e' un NaN o un infinito. */
    inline bool allFinite (const double* s, int count)
    {
        for (int k = 0; k < count; ++k) if (! std::isfinite (s[k])) return false;
        return true;
    }

    inline double coef (double ms, double sr) { return ms <= 0.0 ? 0.0 : std::exp (-1.0 / (ms * 0.001 * sr)); }
    /** Guadagno (lineare) che raggiunge il valore nuovo in modo morbido: niente scalini mentre si muove una manopola.
        A valore fermo moltiplica esattamente per il valore, come prima. Azzerare con reset() in prepareToPlay. */
    struct GainRamp
    {
        float now = -1.0f;   // -1 = parte gia' dal primo valore
        void reset() { now = -1.0f; }
        float next (float target, float k) { return now = (now < 0.0f || std::abs (now - target) < 1.0e-6f) ? target : target + k * (now - target); }
        void apply (AudioBuffer<float>& b, float target, double sr, double ms = 10.0)
        {
            if (now < 0.0f) now = target;
            if (now == target) { if (target != 1.0f) b.applyGain (target); return; }
            const float k = (float) coef (ms, sr);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float g = next (target, k);
                for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, b.getSample (c, i) * g);
            }
        }
    };
    // versioni veloci (float) usate per campione: precisione ampiamente sufficiente per dinamiche
    inline double dB (double g)               { return g > 1.0e-6 ? 6.0205999 * (double) std::log2 ((float) g) : -120.0; }
    inline double fromDb (double d)           { return (double) std::exp2 ((float) (d * 0.16609640474)); }

    //==============================================================================
    // Base comune
    //==============================================================================
    class EffectBase : public AudioPluginInstance
    {
    public:
        explicit EffectBase (const Info& i)
            : AudioPluginInstance (BusesProperties().withInput ("Input", AudioChannelSet::stereo())
                                                    .withOutput ("Output", AudioChannelSet::stereo())),
              info (i) {}

        const Info& info;

        void fillInPluginDescription (PluginDescription& d) const override { d = describe (info); }
        const String getName() const override       { return info.name; }
        void releaseResources() override            {}
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override           { return false; }
        bool producesMidi() const override          { return false; }
        bool hasEditor() const override             { return true; }
        int getNumPrograms() override               { return 1; }
        int getCurrentProgram() override            { return 0; }
        void setCurrentProgram (int) override       {}
        const String getProgramName (int) override  { return {}; }
        void changeProgramName (int, const String&) override {}

        bool isBusesLayoutSupported (const BusesLayout& l) const override
        {
            const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
            return in == out && (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono());
        }

        void getStateInformation (MemoryBlock& mb) override
        {
            XmlElement x ("BMLIVE_AUDITIONFX");
            x.setAttribute ("guid", info.guid);
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
                    x.setAttribute (rp->getParameterID(), rp->convertFrom0to1 (rp->getValue()));
            for (auto& k : extras.getAllKeys())
                x.setAttribute ("x_" + k, extras[k]);
            // valori esatti importati da Audition (bit per bit, in esadecimale): cosi' l'export .sesx resta
            // identico anche dopo aver salvato e riaperto il progetto
            for (auto* p : getParameters())
                if (auto* fp = dynamic_cast<AudioParameterFloat*> (p))
                    if (auto it = importedRaw.find (fp); it != importedRaw.end())
                        x.setAttribute ("ir_" + fp->getParameterID(), bitsToHex (it->second));
            for (auto& [k, v] : importedNorm)
                x.setAttribute ("in_" + String (k), bitsToHex (v));
            saveExtra (x);
            copyXmlToBinary (x, mb);
        }

        void setStateInformation (const void* data, int size) override
        {
            auto x = getXmlFromBinary (data, size);
            if (x == nullptr || ! x->hasTagName ("BMLIVE_AUDITIONFX")) return;
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
                    if (x->hasAttribute (rp->getParameterID()))
                        setReal (*rp, (float) x->getDoubleAttribute (rp->getParameterID()));
            // via i valori dello stato precedente: restano solo quelli salvati in questo
            extras.clear();
            importedRaw.clear();
            importedNorm.clear();
            for (auto* p : getParameters())
                if (auto* fp = dynamic_cast<AudioParameterFloat*> (p))
                    if (x->hasAttribute ("ir_" + fp->getParameterID()))
                        importedRaw[fp] = (float) hexToBits (x->getStringAttribute ("ir_" + fp->getParameterID()));
            for (int i = 0; i < x->getNumAttributes(); ++i)
            {
                const auto name = x->getAttributeName (i);
                if (name.startsWith ("x_"))
                    extras.set (name.substring (2), x->getAttributeValue (i));
                else if (name.startsWith ("in_"))
                    importedNorm[name.substring (3).getIntValue()] = hexToBits (x->getAttributeValue (i));
            }
            loadExtra (*x);
        }

        virtual void saveExtra (XmlElement&) {}
        virtual void loadExtra (const XmlElement&) {}

        /** Legge le impostazioni dall'elemento <component> di un file .sesx di Audition. */
        virtual bool readAudition (const XmlElement& component) = 0;
        /** Scrive le impostazioni nell'elemento <component> (formato Audition). */
        virtual void writeAudition (XmlElement& component) = 0;

        static void setReal (RangedAudioParameter& p, float v)
        {
            p.setValueNotifyingHost (p.convertTo0to1 (p.getNormalisableRange().snapToLegalValue (v)));
        }

        // misure per l'interfaccia
        std::atomic<float> meterA { 0.0f }, meterB { 0.0f }, meterC { 0.0f }, meterD { 0.0f };

        // livelli per far illuminare la finestra con l'audio: misurati solo mentre la finestra e' aperta
        std::atomic<int> editorsOpen { 0 };
        std::atomic<float> visIn { 0.0f }, visOut { 0.0f };
        // picco per canale (S, D) dall'ultima lettura: misure IN e OUT della testata, in dB veri
        std::atomic<float> chIn[2] {}, chOut[2] {};

        /** Ultimi campioni (ingresso mono, uscita L/R) per analizzatore di spettro e vettorscopio delle finestre. */
        struct Analysis
        {
            static constexpr int N = 8192;
            float inM[N] {}, outL[N] {}, outR[N] {};
            std::atomic<uint32> pos { 0 };
        };
        std::atomic<Analysis*> analysis { nullptr };
        std::unique_ptr<Analysis> analysisStore;   // creata alla prima finestra che la chiede, resta fino alla fine dell'effetto
        Analysis* enableAnalysis()
        {
            if (analysisStore == nullptr)
            {
                analysisStore = std::make_unique<Analysis>();
                analysis.store (analysisStore.get(), std::memory_order_release);
            }
            return analysisStore.get();
        }

        void processBlock (AudioBuffer<float>& b, MidiBuffer& m) final
        {
            if (editorsOpen.load (std::memory_order_relaxed) <= 0) { processFx (b, m); return; }
            auto* an = analysis.load (std::memory_order_acquire);
            const int n = b.getNumSamples(), nc = b.getNumChannels();
            uint32 base = 0;
            if (an != nullptr && nc > 0)
            {
                base = an->pos.load (std::memory_order_relaxed);
                const float k = 1.0f / (float) nc;
                for (int i = 0; i < n; ++i)
                {
                    float s = 0.0f;
                    for (int c = 0; c < nc; ++c) s += b.getSample (c, i);
                    an->inM[(base + (uint32) i) & (Analysis::N - 1)] = s * k;
                }
            }
            auto raise = [] (std::atomic<float>& a, float v)
            {
                float cur = a.load (std::memory_order_relaxed);
                while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
            };
            auto peak = [&b, &raise] (std::atomic<float>* ch)
            {
                float p = 0.0f;
                const int num = b.getNumChannels();
                for (int c = 0; c < num; ++c)
                {
                    const float v = b.getMagnitude (c, 0, b.getNumSamples());
                    p = jmax (p, v);
                    if (c < 2) raise (ch[c], v);
                    if (num == 1) raise (ch[1], v);   // mono: le due barre sono uguali
                }
                return p;
            };
            const float pin = peak (chIn);
            processFx (b, m);
            const float pout = peak (chOut);
            if (an != nullptr && nc > 0)
            {
                for (int i = 0; i < n; ++i)
                {
                    const uint32 idx = (base + (uint32) i) & (Analysis::N - 1);
                    an->outL[idx] = b.getSample (0, i);
                    an->outR[idx] = b.getSample (nc > 1 ? 1 : 0, i);
                }
                an->pos.store (base + (uint32) n, std::memory_order_release);
            }
            if (pin > visIn.load (std::memory_order_relaxed)) visIn.store (pin, std::memory_order_relaxed);
            if (pout > visOut.load (std::memory_order_relaxed)) visOut.store (pout, std::memory_order_relaxed);
        }
        /** Elaborazione dell'effetto (processBlock misura i livelli attorno a questa). */
        virtual void processFx (AudioBuffer<float>& b, MidiBuffer& m) = 0;

    protected:
        AudioParameterFloat* addFloat (const String& id, const String& name, float mn, float mx, float def,
                                       const String& unit, int decimals, float centre = 0.0f)
        {
            NormalisableRange<float> r (mn, mx);
            if (centre > mn && centre < mx) r.setSkewForCentre (centre);
            auto attrs = AudioParameterFloatAttributes().withLabel (unit)
                .withStringFromValueFunction ([decimals, unit] (float v, int)
                {
                    // i rapporti (":1") vanno attaccati al numero: "4.0:1"
                    return (decimals == 0 ? String (roundToInt (v)) : String (v, decimals))
                         + (unit.isEmpty() ? String() : unit.startsWithChar (':') ? unit : " " + unit);
                })
                .withValueFromStringFunction ([] (const String& s)
                {
                    // "4:1" -> 4 (senza togliere ":" l'1 del rapporto finirebbe nel numero)
                    return s.upToFirstOccurrenceOf (":", false, false).retainCharacters ("-0123456789.,").replaceCharacter (',', '.').getFloatValue();
                });
            auto p = std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, attrs);
            auto* raw = p.get();
            addHostedParameter (std::move (p));
            return raw;
        }

        AudioParameterBool* addBool (const String& id, const String& name, bool def)
        {
            auto p = std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
            auto* raw = p.get();
            addHostedParameter (std::move (p));
            return raw;
        }

        AudioParameterChoice* addChoice (const String& id, const String& name, const StringArray& items, int def)
        {
            auto p = std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def);
            auto* raw = p.get();
            addHostedParameter (std::move (p));
            return raw;
        }

        StringPairArray extras;   // valori di Audition che non usiamo ma conserviamo per riesportarli identici

        // valori esatti importati da Audition: se il parametro non è stato toccato si riesportano bit per bit
        std::map<const void*, float> importedRaw;
        std::map<int, double> importedNorm;

        void importRaw (AudioParameterFloat* p, float v) { setReal (*p, v); importedRaw[p] = v; }
        float raw (AudioParameterFloat* p) const
        {
            const float cur = p->get();
            auto it = importedRaw.find (p);
            if (it != importedRaw.end() && std::abs (cur - it->second) <= 1.0e-3f * jmax (1.0f, std::abs (it->second)))
                return it->second;
            return cur;
        }
        void rememberNorm (const std::map<int, double>& m) { importedNorm = m; }
        /** double <-> esadecimale dei suoi bit (salvataggio esatto, senza arrotondamenti del testo). */
        static String bitsToHex (double v) { int64 bits = 0; std::memcpy (&bits, &v, sizeof (bits)); return String::toHexString (bits); }
        static double hexToBits (const String& s) { const int64 bits = s.getHexValue64(); double v = 0.0; std::memcpy (&v, &bits, sizeof (v)); return v; }

        /** Latenza dichiarata aggiornata solo fuori dal thread audio. Segue i parametri indicati con watch():
            al cambio ricalcola (subito se si e' sul thread dei messaggi, altrimenti con un AsyncUpdater) e chiama
            setLatencySamples. Il thread audio legge get() e, se i parametri chiedono un valore diverso, chiama
            soltanto requestUpdate() (nessun lock, nessuna allocazione). */
        class LatencyFollower : private AudioProcessorParameter::Listener, private AsyncUpdater
        {
        public:
            LatencyFollower (AudioProcessor& p, std::function<int()> computeFn, int latencyOffset)
                : owner (p), compute (std::move (computeFn)), offset (latencyOffset) {}
            ~LatencyFollower() override
            {
                cancelPendingUpdate();
                for (auto* q : watched) q->removeListener (this);
            }
            void watch (AudioProcessorParameter* q) { watched.push_back (q); q->addListener (this); }
            /** Ricalcola e dichiara la latenza (prepareToPlay o thread dei messaggi, mai il thread audio). */
            int update()
            {
                const int v = compute();
                value.store (v);
                owner.setLatencySamples (jmax (0, v + offset));
                return v;
            }
            int get() const noexcept { return value.load(); }
            void requestUpdate() { triggerAsyncUpdate(); }

        private:
            void parameterValueChanged (int, float) override
            {
                if (MessageManager::existsAndIsCurrentThread()) { cancelPendingUpdate(); update(); }
                else triggerAsyncUpdate();
            }
            void parameterGestureChanged (int, bool) override {}
            void handleAsyncUpdate() override { update(); }

            AudioProcessor& owner;
            std::function<int()> compute;
            const int offset;
            std::atomic<int> value { 0 };
            std::vector<AudioProcessorParameter*> watched;
        };
        void writeP (XmlElement& comp, int index, const String& name, double v) const
        {
            auto it = importedNorm.find (index);
            if (it != importedNorm.end() && std::abs (it->second - v) < 2.0e-5) v = it->second;
            writeParam (comp, index, name, v);
        }
    };

    //==============================================================================
    // Compressore a banda singola
    //==============================================================================
    class Compressor : public EffectBase
    {
    public:
        explicit Compressor (const Info& i) : EffectBase (i)
        {
            threshold = addFloat ("threshold", "Soglia", -60.0f, 0.0f, -20.0f, "dB", 1);
            ratio     = addFloat ("ratio", "Rapporto", 1.0f, 30.0f, 4.0f, ":1", 1, 6.0f);
            attack    = addFloat ("attack", "Attacco", 0.0f, 500.0f, 10.0f, "ms", 1, 50.0f);
            release   = addFloat ("release", "Rilascio", 0.0f, 5000.0f, 100.0f, "ms", 1, 500.0f);
            outGain   = addFloat ("gain", "Guadagno di output", -30.0f, 30.0f, 0.0f, "dB", 1);
            cleanDet  = addBool  ("cleanDet", "Rilevatore pulito", true);
        }

        // progetti salvati prima del rilevatore pulito: restano col rilevatore di allora, stesso suono
        void loadExtra (const XmlElement& x) override { if (! x.hasAttribute (cleanDet->getParameterID())) *cleanDet = false; }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr; gr = 0.0;
            slotLen = jmax (1, (int) std::lround (0.001 * sr));
            holdPk.fill (0.0f); holdMax = curPk = 0.0f; slotPos = slotIdx = 0;
            started = false;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            const double thrT = threshold->get(), slopeT = 1.0 / jmax (1.0f, ratio->get()) - 1.0, makeupT = outGain->get();
            if (! started) { thr = thrT; slope = slopeT; makeup = makeupT; started = true; }
            const double ks = coef (8.0, sampleRate);   // controlli mossi: valori sfumati in ~8 ms, niente scalini
            const bool clean = cleanDet->get();
            // rilevatore pulito: rilascio sotto 3 ms = 3 ms, piu' corto seguirebbe i gradini del rilevatore
            const double ca = coef (attack->get(), sampleRate), cr = coef (clean ? jmax (3.0f, release->get()) : release->get(), sampleRate);
            float minGr = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                float pk = 0.0f;
                for (int c = 0; c < nc; ++c) pk = jmax (pk, std::abs (b.getSample (c, i)));
                // picco tenuto per ~12 ms (mezzo ciclo fino a 42 Hz): il guadagno segue il volume e non la singola onda.
                // Senza, sui bassi il guadagno ondeggiava a ogni ciclo (distorsione) e la riduzione restava sotto la curva
                curPk = jmax (curPk, pk);
                const double over = dB (clean ? jmax (holdMax, curPk) : pk) - thr;
                if (++slotPos >= slotLen)
                {
                    slotPos = 0;
                    holdPk[(size_t) slotIdx] = curPk; slotIdx = (slotIdx + 1) % (int) holdPk.size();
                    curPk = 0.0f;
                    holdMax = *std::max_element (holdPk.begin(), holdPk.end());
                }
                const double target = over > 0.0 ? over * slope : 0.0;
                const double k = target < gr ? ca : cr;
                gr = target + k * (gr - target);
                thr = thrT + ks * (thr - thrT); slope = slopeT + ks * (slope - slopeT); makeup = makeupT + ks * (makeup - makeupT);
                const float g = (float) fromDb (gr + makeup);
                for (int c = 0; c < nc; ++c) b.setSample (c, i, b.getSample (c, i) * g);
                minGr = jmin (minGr, (float) gr);
            }
            if (! std::isfinite (gr) || ! std::isfinite (holdMax) || ! std::isfinite (curPk)) { gr = 0.0; holdPk.fill (0.0f); holdMax = curPk = 0.0f; }
            meterA = minGr;
        }

        // chunk Audition: 8 byte di intestazione, int32 numero valori, poi float: guadagno, soglia, rapporto, attacco, rilascio, (riservato)
        bool readAudition (const XmlElement& comp) override
        {
            auto mb = readChunk (comp);
            if (mb.getSize() < 12) return false;
            MemoryInputStream in (mb, false);
            char hdr[8]; in.read (hdr, 8);
            const int count = in.readInt();
            if (count < 5 || mb.getSize() < (size_t) 12 + (size_t) count * 4) return false;
            float v[5] {};
            for (auto& x : v) x = in.readFloat();
            importRaw (outGain, v[0]); importRaw (threshold, v[1]); importRaw (ratio, v[2]);
            importRaw (attack, v[3]);  importRaw (release, v[4]);
            *cleanDet = false;   // impostazioni di Audition: rilevatore classico, come sempre finora
            extras.set ("header", String::toHexString (hdr, 8, 0));
            // valori oltre i cinque usati (riservati): conservati byte per byte, tutti, per riesportarli identici
            const auto* bytes = static_cast<const uint8*> (mb.getData()) + 32;
            extras.set ("tail", String::toHexString (bytes, (count - 5) * 4, 0));
            uint32 reserved = 0;
            if (count > 5) std::memcpy (&reserved, bytes, sizeof (reserved));
            extras.set ("reserved", String::toHexString ((int) reserved));   // vecchio formato dei progetti
            return true;
        }

        void writeAudition (XmlElement& comp) override
        {
            MemoryBlock mb;
            MemoryOutputStream o (mb, false);
            // intestazione: quella importata se c'e', altrimenti quella standard
            const uint8 defHdr[8] = { 0x01, 0x20, 0x6e, 0x61, 0x66, 0x65, 0x74, 0x53 };
            MemoryBlock hdr;
            if (extras.containsKey ("header")) hdr.loadFromHexString (extras["header"]);
            if (hdr.getSize() == 8) o.write (hdr.getData(), 8);
            else o.write (defHdr, 8);
            // valori riservati importati (tutti); senza importazione un solo valore riservato
            MemoryBlock tail;
            const bool hasTail = extras.containsKey ("tail");
            if (hasTail) tail.loadFromHexString (extras["tail"]);
            const int extra = hasTail ? (int) tail.getSize() / 4 : 1;
            o.writeInt (5 + extra);
            for (float v : { raw (outGain), raw (threshold), raw (ratio), raw (attack), raw (release) })
                o.writeFloat (v);
            if (hasTail) o.write (tail.getData(), (size_t) extra * 4);
            else o.writeInt ((int) (uint32) extras["reserved"].getHexValue64());   // valore riservato, riscritto identico
            o.flush();
            writeChunk (comp, mb);
        }

        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *threshold, *ratio, *attack, *release, *outGain;
        AudioParameterBool* cleanDet;

    private:
        double sampleRate = 48000.0, gr = 0.0;
        double thr = -20.0, slope = -0.75, makeup = 0.0;   // valori sfumati
        bool started = false;
        std::array<float, 12> holdPk {};   // massimi degli ultimi 12 ms, uno per ms
        float holdMax = 0.0f, curPk = 0.0f;
        int slotLen = 48, slotPos = 0, slotIdx = 0;
    };

    /** Valore di un controllo che raggiunge quello nuovo con una curva a S (due passa-basso in serie): ne' scalini ne'
        spigoli, che sui salti grandi si sentono come click. Fermo vale esattamente il valore chiesto.
        Va avanti a campioni e non a blocchi: stesso risultato con ogni buffer. reset() in prepareToPlay. */
    struct Glide
    {
        double lag = 0.0, v = 0.0;
        bool on = false;   // false = parte gia' dal primo valore
        void reset() { on = false; }
        /** A inizio blocco: true se c'e' strada da fare. */
        bool start (double target) { if (! on) { lag = v = target; on = true; } return v != target || lag != target; }
        /** Un campione avanti; true finche' il valore cambia. */
        bool step (double target, double k)
        {
            if (v == target && lag == target) return false;
            lag = target + k * (lag - target);
            v = lag + k * (v - lag);
            if (std::abs (lag - target) < 1.0e-6 && std::abs (v - target) < 1.0e-6) lag = v = target;
            return true;
        }
    };
    inline constexpr double glideMs = 5.0;   // per ciascuno dei due passa-basso: in tutto circa 10 ms
    /** Peso (0..1, curva a S) di una dissolvenza lunga len campioni. */
    inline float fadeWeight (int pos, int len) { const float t = (float) (pos + 1) / (float) len; return t >= 1.0f ? 1.0f : t * t * (3.0f - 2.0f * t); }

    //==============================================================================
    // Dinamiche (gate automatico, compressore, espansore, limitatore)
    //==============================================================================
    class Dynamics : public EffectBase
    {
    public:
        explicit Dynamics (const Info& i) : EffectBase (i)
        {
            gateOn   = addBool  ("gateOn", "Controllo gate automatico", true);
            gateThr  = addFloat ("gateThr", "Gate - Soglia", -80.0f, 0.0f, -50.0f, "dB", 1);
            gateAtk  = addFloat ("gateAtk", "Gate - Attacco", 0.0f, 1000.0f, 10.0f, "ms", 1, 50.0f);
            gateRel  = addFloat ("gateRel", "Gate - Rilascio", 0.0f, 5000.0f, 100.0f, "ms", 0, 300.0f);
            gateHold = addFloat ("gateHold", "Gate - Blocco", 0.0f, 1000.0f, 1.0f, "ms", 0, 50.0f);

            compOn     = addBool  ("compOn", "Compressore", false);
            compThr    = addFloat ("compThr", "Compressore - Soglia", -60.0f, 0.0f, -20.0f, "dB", 1);
            compRatio  = addFloat ("compRatio", "Compressore - Rapporto", 1.0f, 30.0f, 4.0f, ":1", 1, 6.0f);
            compAtk    = addFloat ("compAtk", "Compressore - Attacco", 0.0f, 500.0f, 1.0f, "ms", 1, 20.0f);
            compRel    = addFloat ("compRel", "Compressore - Rilascio", 0.0f, 5000.0f, 50.0f, "ms", 0, 300.0f);
            compMakeup = addFloat ("compMakeup", "Compressore - Make-up", -30.0f, 30.0f, 0.0f, "dB", 1);

            expOn    = addBool  ("expOn", "Espansore", true);
            expThr   = addFloat ("expThr", "Espansore - Soglia", -80.0f, 0.0f, -47.0f, "dB", 1);
            expRatio = addFloat ("expRatio", "Espansore - Rapporto", 1.0f, 30.0f, 2.0f, ":1", 1, 6.0f);

            limOn  = addBool  ("limOn", "Limitatore", false);
            limThr = addFloat ("limThr", "Limitatore - Soglia", -60.0f, 0.0f, -1.0f, "dB", 1);
            limRel = addFloat ("limRel", "Limitatore - Rilascio", 0.0f, 5000.0f, 50.0f, "ms", 0, 300.0f);
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr; env = 0.0; gateGain = 1.0; holdLeft = 0; compGr = expGr = 0.0; limGain = 1.0;
            for (auto& g : gl) g.reset();
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            const double sr = sampleRate;
            // controlli mossi e moduli accesi/spenti: valori sfumati, niente scalini
            double tgt[numGlides];
            tgt[gMix] = gateOn->get() ? 1.0 : 0.0; tgt[cMix] = compOn->get() ? 1.0 : 0.0;
            tgt[eMix] = expOn->get() ? 1.0 : 0.0;  tgt[lMix] = limOn->get() ? 1.0 : 0.0;
            tgt[cThr] = compThr->get(); tgt[cSlope] = 1.0 / jmax (1.0f, compRatio->get()) - 1.0;
            tgt[cAtk] = compAtk->get(); tgt[cRel] = compRel->get(); tgt[cMakeup] = compMakeup->get();
            tgt[eThr] = expThr->get();  tgt[eSlope] = expRatio->get() - 1.0;
            tgt[lThr] = limThr->get();  tgt[lRel] = limRel->get();
            bool moving = false;
            for (size_t k = 0; k < numGlides; ++k) moving = gl[k].start (tgt[k]) || moving;
            const double ks = coef (glideMs, sr);

            const double gThr = gateThr->get();
            const double gUp = 1.0 / jmax (1.0, gateAtk->get() * 0.001 * sr);
            const double gDown = 1.0 / jmax (1.0, gateRel->get() * 0.001 * sr);
            const int holdSamples = (int) (gateHold->get() * 0.001 * sr);

            double ca = coef (gl[cAtk].v, sr), cr = coef (gl[cRel].v, sr);
            const double ea = coef (1.0, sr), er = coef (30.0, sr);
            double lThrLin = fromDb (gl[lThr].v), lr = coef (gl[lRel].v, sr);
            const double envRel = coef (10.0, sr);

            int gateState = 0;   // 0 chiuso, 1 aperto, 2 in apertura, 3 in chiusura
            float minComp = 0.0f, minExp = 0.0f;
            bool limiting = false;

            for (int i = 0; i < n; ++i)
            {
                float pk = 0.0f;
                for (int c = 0; c < nc; ++c) pk = jmax (pk, std::abs (b.getSample (c, i)));
                env = jmax ((double) pk, env * envRel);
                const double envDb = dB (env);

                if (moving)
                {
                    moving = false;
                    for (size_t k = 0; k < numGlides; ++k) moving = gl[k].step (tgt[k], ks) || moving;
                    ca = coef (gl[cAtk].v, sr); cr = coef (gl[cRel].v, sr);
                    lThrLin = fromDb (gl[lThr].v); lr = coef (gl[lRel].v, sr);
                }

                double g = 1.0;
                // modulo spento del tutto: stato a riposo, cosi' alla riaccensione non torna un guadagno vecchio
                if (const double mix = gl[gMix].v; mix > 0.0)
                {
                    double target;
                    if (envDb >= gThr) { holdLeft = holdSamples; target = 1.0; }
                    else if (holdLeft > 0) { --holdLeft; target = 1.0; }
                    else target = 0.0;
                    if (gateGain < target)      { gateGain = jmin (target, gateGain + gUp);   gateState = 2; }
                    else if (gateGain > target) { gateGain = jmax (target, gateGain - gDown); gateState = 3; }
                    else gateState = target > 0.5 ? 1 : 0;
                    g *= mix == 1.0 ? gateGain : 1.0 + mix * (gateGain - 1.0);
                }
                else { gateGain = 1.0; holdLeft = 0; }

                if (const double mix = gl[eMix].v; mix > 0.0)
                {
                    const double under = envDb - gl[eThr].v;
                    const double target = under < 0.0 ? jmax (-96.0, under * gl[eSlope].v) : 0.0;
                    expGr = target + (target < expGr ? er : ea) * (expGr - target);
                    g *= fromDb (expGr * mix);
                    minExp = jmin (minExp, (float) expGr);
                }
                else expGr = 0.0;

                if (const double mix = gl[cMix].v; mix > 0.0)
                {
                    const double over = dB (pk) - gl[cThr].v;
                    const double target = over > 0.0 ? over * gl[cSlope].v : 0.0;
                    compGr = target + (target < compGr ? ca : cr) * (compGr - target);
                    g *= fromDb ((compGr + gl[cMakeup].v) * mix);
                    minComp = jmin (minComp, (float) compGr);
                }
                else compGr = 0.0;

                if (const double mix = gl[lMix].v; mix > 0.0)
                {
                    const double outPk = pk * g;
                    const double need = outPk > lThrLin ? lThrLin / outPk : 1.0;
                    if (need < limGain) { limGain = need; limiting = true; }
                    else limGain = need + lr * (limGain - need);
                    g *= mix == 1.0 ? limGain : 1.0 + mix * (limGain - 1.0);
                }
                else limGain = 1.0;

                for (int c = 0; c < nc; ++c) b.setSample (c, i, (float) (b.getSample (c, i) * g));
            }
            meterA = (float) gateState;
            meterB = minComp;
            meterC = minExp;
            meterD = limiting ? 1.0f : 0.0f;
        }

        // chunk Audition (60 byte): int32 versione(18) | u8 gate | 4f | u8 comp | 5f | u8 esp | 2f | u8 lim | 2f
        bool readAudition (const XmlElement& comp) override
        {
            auto mb = readChunk (comp);
            if (mb.getSize() < 60) return false;
            MemoryInputStream in (mb, false);
            extras.set ("version", String (in.readInt()));
            auto flag = [&] (AudioParameterBool* p) { *p = in.readByte() != 0; };
            auto f = [&] (AudioParameterFloat* p) { importRaw (p, in.readFloat()); };
            flag (gateOn); f (gateThr); f (gateAtk); f (gateRel); f (gateHold);
            flag (compOn); f (compThr); f (compRatio); f (compAtk); f (compRel); f (compMakeup);
            flag (expOn);  f (expThr); f (expRatio);
            flag (limOn);  f (limThr); f (limRel);
            return true;
        }

        void writeAudition (XmlElement& comp) override
        {
            MemoryBlock mb;
            MemoryOutputStream o (mb, false);
            o.writeInt (extras.containsKey ("version") ? extras["version"].getIntValue() : 18);
            auto flag = [&] (AudioParameterBool* p) { o.writeByte (p->get() ? 1 : 0); };
            auto f = [&] (AudioParameterFloat* p) { o.writeFloat (raw (p)); };
            flag (gateOn); f (gateThr); f (gateAtk); f (gateRel); f (gateHold);
            flag (compOn); f (compThr); f (compRatio); f (compAtk); f (compRel); f (compMakeup);
            flag (expOn);  f (expThr); f (expRatio);
            flag (limOn);  f (limThr); f (limRel);
            o.flush();
            writeChunk (comp, mb);
        }

        AudioProcessorEditor* createEditor() override;

        AudioParameterBool *gateOn, *compOn, *expOn, *limOn;
        AudioParameterFloat *gateThr, *gateAtk, *gateRel, *gateHold,
                            *compThr, *compRatio, *compAtk, *compRel, *compMakeup,
                            *expThr, *expRatio, *limThr, *limRel;

    private:
        double sampleRate = 48000.0, env = 0.0, gateGain = 1.0, compGr = 0.0, expGr = 0.0, limGain = 1.0;
        int holdLeft = 0;
        // valori sfumati: quanto e' acceso ogni modulo (0..1) e i controlli che cambiano il guadagno
        enum : size_t { gMix, cMix, eMix, lMix, cThr, cSlope, cAtk, cRel, cMakeup, eThr, eSlope, lThr, lRel, numGlides };
        std::array<Glide, numGlides> gl;
    };

    //==============================================================================
    // Limitatore rigido (look-ahead, brickwall)
    //==============================================================================
    class HardLimiter : public EffectBase
    {
    public:
        explicit HardLimiter (const Info& i) : EffectBase (i)
        {
            ceiling   = addFloat ("ceiling", "Ampiezza massima", -100.0f, 0.0f, -0.1f, "dB", 1, -12.0f);
            boost     = addFloat ("boost", "Incrementa input", -100.0f, 50.0f, 0.0f, "dB", 1, 0.0f);
            // da 0,5 ms (Audition parte da 5 ms: nei .sesx i valori piu' bassi vengono scritti come 5 ms).
            // Predefinito 1,5 ms come i limitatori di riferimento: latenza bassa, picchi gestiti senza distorsione udibile
            lookahead = addFloat ("lookahead", "Tempo look-ahead", 0.5f, 20.0f, 1.5f, "ms", 1);
            release   = addFloat ("release", "Tempo di rilascio", 40.0f, 200.0f, 40.0f, "ms", 0);
            link      = addBool  ("link", "Collega canali", true);
            relToCeil = addBool  ("relToCeiling", "Decadimento rispetto al valore ceiling", true);
            truePeak  = addBool  ("truePeak", "Limita picco effettivo", false);
            zeroLat   = addBool  ("zeroLatency", "Latenza zero", false);   // solo BACKQUALIZER (non esiste in Audition)
            latency.watch (lookahead);
            latency.watch (zeroLat);
        }

        void prepareToPlay (double sr, int) override
        {
            sampleRate = sr;
            capacity = (int) std::ceil (0.021 * sr) + 8;
            for (auto& s : st) s.init (capacity);
            for (auto& s : oldSt) s.init (capacity);
            for (auto& d : delay) { d.assign ((size_t) capacity, 0.0f); }
            for (auto& d : peaks) d.assign ((size_t) capacity, 0.0f);
            boostDb.reset();
            fadePos = -1; fadeLen = jmax (1, (int) std::lround (0.010 * sr));
            split = false; sameRun = 0;
            for (auto& d : tpPeaks) d.assign ((size_t) capacity, 0.0f);
            writePos = 0;
            currentL = -1;
            latency.update();
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();
            // la latenza la dichiara il thread dei messaggi (LatencyFollower): qui si legge soltanto
            if (lookaheadFromParams() != latency.get()) latency.requestUpdate();
            const int L = jlimit (1, jmax (1, capacity - 2), latency.get());
            const double rc = coef (release->get(), sampleRate);
            const double ceil = fromDb (ceiling->get());
            const bool linked = link->get() || nc < 2, tp = truePeak->get();
            if (currentL < 0) { currentL = L; currentCeil = ceil; currentTp = tp; }
            const double boostT = boost->get(), ks = coef (glideMs, sampleRate);   // boost sfumato: niente scalini
            bool moving = boostDb.start (boostT);
            float in = (float) fromDb (boostDb.v);
            // con i canali collegati st[1] non viene aggiornato: allo scollegamento riparte dallo stato di st[0].
            // Al ricollegamento resta attivo (con lo stesso picco di st[0]) finche' i due guadagni coincidono
            if (! linked && ! split) { st[1].copyFrom (st[0]); oldSt[1].copyFrom (oldSt[0]); split = true; }
            if (! linked) sameRun = 0;
            float minGain = 1.0f;

            for (int i = 0; i < n; ++i)
            {
                if (moving)
                {
                    moving = boostDb.step (boostT, ks);
                    in = (float) fromDb (boostDb.v);
                }
                // look-ahead, ceiling o picco effettivo cambiati (una dissolvenza alla volta: l'ultimo valore arriva comunque)
                if (fadePos < 0 && (L != currentL || ceil != currentCeil || tp != currentTp)) startFade (L, ceil, tp, linked && nc > 1, rc);
                float x[2] = { b.getSample (0, i) * in, nc > 1 ? b.getSample (1, i) * in : 0.0f };
                float pks[2] = { 0.0f, 0.0f };
                for (int c = 0; c < nc; ++c)
                {
                    const float pk = std::abs (x[c]);
                    pks[c] = pk >= 0.0f ? pk : 0.0f;   // un NaN non deve nascondere il picco dell'altro canale
                }
                if (linked && nc > 1) pks[0] = pks[1] = jmax (pks[0], pks[1]);

                for (int c = 0; c < nc; ++c) { delay[(size_t) c][(size_t) writePos] = x[c]; peaks[(size_t) c][(size_t) writePos] = pks[c]; }
                if (currentTp || (fadePos >= 0 && oldTp)) findTruePeaks (writePos, linked && nc > 1);

                float y[2];
                minGain = jmin (minGain, limitSample (st, currentL, currentCeil, currentTp, rc, nc, y));
                if (fadePos >= 0)
                {
                    // catena vecchia (sotto il suo ceiling) e nuova (gia' sotto quello nuovo) in dissolvenza
                    float o[2];
                    limitSample (oldSt, oldL, oldCeil, oldTp, rc, nc, o);
                    const float w = fadeWeight (fadePos, fadeLen);
                    for (int c = 0; c < nc; ++c) y[c] = o[c] + w * (y[c] - o[c]);
                    if (++fadePos >= fadeLen) fadePos = -1;
                }
                else if (split && linked && nc > 1)
                {
                    sameRun = std::abs (st[0].r - st[1].r) < 1.0e-7 ? sameRun + 1 : 0;
                    if (sameRun > currentL) { split = false; sameRun = 0; }
                }
                for (int c = 0; c < nc; ++c) b.setSample (c, i, y[c]);
                writePos = (writePos + 1) % capacity;
            }
            meterA = (float) dB (minGain);
        }

        bool readAudition (const XmlElement& comp) override
        {
            auto p = readParams (comp);
            if (p.empty()) return false;
            rememberNorm (p);
            auto get = [&] (int k, double def) { auto it = p.find (k); return it != p.end() ? it->second : def; };
            setReal (*ceiling,   (float) (-100.0 + get (0, 0.999) * 100.0));
            setReal (*boost,     (float) (-100.0 + get (1, 2.0 / 3.0) * 150.0));
            setReal (*lookahead, (float) (5.0 + get (2, 0.0) * 15.0));
            setReal (*release,   (float) (40.0 + get (3, 0.0) * 160.0));
            *link      = get (4, 1) > 0.5;
            *relToCeil = get (5, 1) > 0.5;
            *truePeak  = get (6, 0) > 0.5;
            return true;
        }

        void writeAudition (XmlElement& comp) override
        {
            writeP (comp, 0, "Ampiezza massima", (ceiling->get() + 100.0) / 100.0);
            writeP (comp, 1, "Incrementa input", (boost->get() + 100.0) / 150.0);
            writeP (comp, 2, "Tempo look-ahead", jmax (0.0, (lookahead->get() - 5.0) / 15.0));
            writeP (comp, 3, "Tempo di rilascio", (release->get() - 40.0) / 160.0);
            writeP (comp, 4, "Collega canali", link->get() ? 1 : 0);
            writeP (comp, 5, "Decadimento rispetto al valore ceiling", relToCeil->get() ? 1 : 0);
            writeP (comp, 6, "Limita picco effettivo", truePeak->get() ? 1 : 0);
        }

        AudioProcessorEditor* createEditor() override;

        AudioParameterFloat *ceiling, *boost, *lookahead, *release;
        AudioParameterBool *link, *truePeak, *zeroLat;
        // relToCeil: solo per compatibilita' con Audition (letto e riscritto nei .sesx), il DSP non lo usa:
        // il rilascio e' sempre verso guadagno 1
        AudioParameterBool* relToCeil;

    private:
        /** Look-ahead in campioni chiesto dai parametri (la latenza dichiarata e' questo valore - 1). */
        int lookaheadFromParams() const
        {
            // latenza zero: niente look-ahead, il guadagno scende all'istante sul campione stesso
            // (il picco resta sempre sotto il ceiling; sui transitori molto forti suona un po' piu' duro)
            return zeroLat->get() ? 1 : jlimit (1, jmax (1, capacity - 2), (int) std::round (lookahead->get() * 0.001 * sampleRate));
        }

        LatencyFollower latency { *this, [this] { return lookaheadFromParams(); }, -1 };

        /** Minimo scorrevole sul look-ahead + rilascio + media mobile: il guadagno arriva al valore
            necessario esattamente quando il picco esce, senza superare mai il ceiling. */
        struct State
        {
            std::vector<double> hv; std::vector<int> hi;    // deque monotona (valori/indici)
            std::vector<double> box;                         // ultimi L valori dopo il rilascio
            int head = 0, tail = 0, cap = 0, t = 0, boxPos = 0;
            double boxSum = 0.0, r = 1.0;

            void init (int c) { cap = c; hv.assign ((size_t) c, 1.0); hi.assign ((size_t) c, 0); box.assign ((size_t) c, 1.0); reset(); }
            void reset() { head = tail = 0; t = 0; boxPos = 0; boxSum = 0.0; r = 1.0; seed = 1.0; std::fill (box.begin(), box.end(), 1.0); boxFill = 0; }
            /** Come reset, ma la media mobile e il rilascio partono dal guadagno g. */
            void reseed (double g) { reset(); seed = r = g; }
            int boxFill = 0;
            double seed = 1.0;

            /** Copia lo stato di o (stessa capacita': nessuna allocazione). */
            void copyFrom (const State& o)
            {
                if (o.cap != cap || hv.size() != o.hv.size() || hi.size() != o.hi.size() || box.size() != o.box.size()) { reset(); return; }
                std::copy (o.hv.begin(), o.hv.end(), hv.begin());
                std::copy (o.hi.begin(), o.hi.end(), hi.begin());
                std::copy (o.box.begin(), o.box.end(), box.begin());
                head = o.head; tail = o.tail; t = o.t; boxPos = o.boxPos; boxSum = o.boxSum; r = o.r; boxFill = o.boxFill; seed = o.seed;
            }

            double push (double v, int L, double rc)
            {
                // deque circolare
                while (tail != head && hv[(size_t) ((tail - 1 + cap) % cap)] >= v) tail = (tail - 1 + cap) % cap;
                hv[(size_t) tail] = v; hi[(size_t) tail] = t; tail = (tail + 1) % cap;
                while (hi[(size_t) head] <= t - L) head = (head + 1) % cap;
                const double h = hv[(size_t) head];
                ++t;
                if (t > (1 << 30)) { for (int k = head; k != tail; k = (k + 1) % cap) hi[(size_t) k] -= (1 << 29); t -= (1 << 29); }

                r = h < r ? h : h + rc * (r - h);

                // media mobile su L campioni
                if (boxFill < L) { boxFill = L; boxSum = 0.0; for (int k = 0; k < L; ++k) { box[(size_t) k] = seed; boxSum += seed; } boxPos = 0; }
                boxSum += r - box[(size_t) boxPos];
                box[(size_t) boxPos] = r;
                boxPos = (boxPos + 1) % L;
                return jmin (1.0, boxSum / L);
            }
        };

        /** Guadagno che porta il picco pk al ceiling. */
        static double needFor (float pk, double ceil) { return pk > ceil ? ceil / pk : 1.0; }

        // picco effettivo: 8 punti per campione, filtro a fase lineare da 32 prese per punto (come ITU-R BS.1770 ma piu' fitto:
        // con 4 punti e 12 prese una nota acuta sfugge di 0,3-0,7 dB). La stima arriva tpDelay campioni dopo
        static constexpr int tpTaps = 32, tpDelay = tpTaps / 2, tpPhases = 8;
        struct Interp
        {
            alignas (16) float h[tpTaps][tpPhases];
            Interp()
            {
                auto bessel = [] (double x) { double sum = 1.0, t = 1.0; for (int k = 1; k < 30; ++k) { t *= x * x / (4.0 * k * k); sum += t; } return sum; };
                for (int q = 0; q < tpPhases; ++q)
                    for (int k = 0; k < tpTaps; ++k)
                    {
                        const double d = k - (tpDelay - 1) - q / (double) tpPhases, w = d / tpDelay;
                        const double a = MathConstants<double>::pi * d;
                        h[k][q] = (float) ((std::abs (d) < 1.0e-9 ? 1.0 : std::sin (a) / a) * bessel (5.0 * std::sqrt (jmax (0.0, 1.0 - w * w))) / bessel (5.0));
                    }
            }
        };

        /** Picco tra il campione pos - tpDelay e il successivo. */
        float betweenSamples (int c, int pos) const
        {
            float wrap[tpTaps];
            const auto& line = delay[(size_t) c];
            const int from = pos - (tpTaps - 1);
            const float* x = line.data() + from;
            if (from < 0) { for (int k = 0; k < tpTaps; ++k) wrap[k] = line[(size_t) ((from + k + capacity) % capacity)]; x = wrap; }
            float acc[tpPhases] {};
            for (int k = 0; k < tpTaps; ++k)
                for (int q = 0; q < tpPhases; ++q) acc[q] += interp.h[k][q] * x[k];
            float m = 0.0f;
            for (float v : acc) m = jmax (m, std::abs (v));
            return m;
        }
        void findTruePeaks (int pos, bool linkedPair)
        {
            float a = betweenSamples (0, pos), b = betweenSamples (1, pos);
            if (linkedPair) a = b = jmax (a, b);
            tpPeaks[0][(size_t) pos] = a; tpPeaks[1][(size_t) pos] = b;
        }

        /** Ritardo della stima da togliere al look-ahead: cosi' la latenza dichiarata non cambia. */
        static int tpShift (int L, bool tp) { return tp ? jmin (tpDelay, L - 1) : 0; }
        /** Picco da tenere sotto il ceiling, per una catena con questo look-ahead. */
        float peakAt (int c, int pos, int L, bool tp) const
        {
            if (! tp) return peaks[c][(size_t) pos];
            const int d = tpShift (L, tp);
            float pk = jmax (tpPeaks[c][(size_t) pos], peaks[c][(size_t) ((pos - d + capacity) % capacity)]);
            if (d < tpDelay)
            {
                // latenza zero: la stima buona arriva tardi, intanto ne vale una corta (cubica, 2 campioni di ritardo)
                auto x = [&] (int k) { return delay[c][(size_t) ((pos - k + capacity) % capacity)]; };
                pk = jmax (pk, std::abs (0.5625f * (x (1) + x (2)) - 0.0625f * (x (0) + x (3))));
            }
            return pk;
        }

        /** Un campione della catena s con look-ahead L: uscita in y (ritardo L - 1), restituisce il guadagno piu' basso. */
        float limitSample (State* s, int L, double ceil, bool tp, double rc, int nc, float* y)
        {
            const int len = L - tpShift (L, tp);
            const size_t rd = (size_t) ((writePos - (L - 1) + capacity) % capacity);
            const float top = (float) ceil;
            double g[2];
            g[0] = s[0].push (needFor (peakAt (0, writePos, L, tp), ceil), len, rc);
            g[1] = split && nc > 1 ? s[1].push (needFor (peakAt (1, writePos, L, tp), ceil), len, rc) : g[0];
            for (int c = 0; c < nc; ++c) y[c] = jlimit (-top, top, delay[(size_t) c][rd] * (float) g[c]);
            return (float) jmin (g[0], g[1]);
        }

        /** Look-ahead, ceiling o picco effettivo cambiati: la catena attuale continua come "vecchia"; la nuova si ricostruisce ripassando
            i picchi degli ultimi 21 ms, cosi' sta sotto il ceiling nuovo dal primo campione, senza tagli secchi. */
        void startFade (int L, double ceil, bool tp, bool linkedPair, double rc)
        {
            const int len = L - tpShift (L, tp);
            if (tp && ! currentTp)
            {
                // appena acceso: stime mancanti ricalcolate solo per i campioni ancora in viaggio
                for (auto& p : tpPeaks) std::fill (p.begin(), p.end(), 0.0f);
                for (int k = jmin (L + tpDelay, capacity - tpTaps); k >= 1; --k) findTruePeaks ((writePos - k + capacity) % capacity, linkedPair);
            }
            for (int c = 0; c < 2; ++c)
            {
                std::swap (oldSt[c], st[c]);   // scambio di memoria gia' pronta: nessuna allocazione
                const auto& o = oldSt[c];
                st[c].reseed (o.boxFill > 0 ? jlimit (0.0, 1.0, o.boxSum / o.boxFill) : 1.0);
                for (int k = capacity - 1 - tpDelay; k >= 1; --k)
                    st[c].push (needFor (peakAt (c, (writePos - k + capacity) % capacity, L, tp), ceil), len, rc);
            }
            oldL = currentL; currentL = L; oldCeil = currentCeil; currentCeil = ceil; oldTp = currentTp; currentTp = tp; fadePos = 0;
        }

        double sampleRate = 48000.0, currentCeil = 1.0, oldCeil = 1.0;
        int capacity = 1024, writePos = 0, currentL = -1, oldL = 1;
        int fadePos = -1, fadeLen = 1;   // dissolvenza di look-ahead, ceiling e picco effettivo (campioni); -1 = nessuna
        bool split = false;              // st[1] attivo (canali scollegati, o ricollegati da poco)
        int sameRun = 0;                 // campioni consecutivi in cui i due rilasci coincidono
        Glide boostDb;
        State st[2], oldSt[2];
        std::vector<float> peaks[2];     // picchi degli ultimi campioni (per ricostruire la catena)
        std::vector<float> tpPeaks[2];   // picchi tra i campioni (solo con "picco effettivo" acceso)
        std::vector<float> delay[2];
        bool currentTp = false, oldTp = false;
        inline static const Interp interp;
    };

    //==============================================================================
    // Equalizzatore parametrico
    //==============================================================================
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

        std::complex<double> response (double w) const
        {
            const std::complex<double> z1 = std::polar (1.0, -w);
            return response (z1, z1 * z1);
        }

        /** Come response (w), con z1 = e^(-jw) e z2 = z1^2 gia' calcolati: nelle curve si calcolano una volta
            per frequenza invece che per ogni filtro. */
        std::complex<double> response (std::complex<double> z1, std::complex<double> z2) const
        {
            return (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
        }

        static Biquad norm (double b0, double b1, double b2, double a0, double a1, double a2)
        {
            return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
        }

        static Biquad peak (double sr, double f, double q, double gainDb)
        {
            const double A = std::pow (10.0, gainDb / 40.0), w = MathConstants<double>::twoPi * f / sr;
            const double al = std::sin (w) / (2.0 * jmax (0.01, q)), cs = std::cos (w);
            return norm (1 + al * A, -2 * cs, 1 - al * A, 1 + al / A, -2 * cs, 1 - al / A);
        }
        static Biquad lowShelf2 (double sr, double f, double gainDb)
        {
            const double A = std::pow (10.0, gainDb / 40.0), w = MathConstants<double>::twoPi * f / sr;
            const double cs = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
            return norm (A * ((A + 1) - (A - 1) * cs + sA), 2 * A * ((A - 1) - (A + 1) * cs), A * ((A + 1) - (A - 1) * cs - sA),
                         (A + 1) + (A - 1) * cs + sA, -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - sA);
        }
        static Biquad highShelf2 (double sr, double f, double gainDb)
        {
            const double A = std::pow (10.0, gainDb / 40.0), w = MathConstants<double>::twoPi * f / sr;
            const double cs = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt (2.0), sA = 2 * std::sqrt (A) * al;
            return norm (A * ((A + 1) + (A - 1) * cs + sA), -2 * A * ((A - 1) + (A + 1) * cs), A * ((A + 1) + (A - 1) * cs - sA),
                         (A + 1) - (A - 1) * cs + sA, 2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - sA);
        }
        static Biquad lowShelf1 (double sr, double f, double gainDb)
        {
            const double K = std::tan (MathConstants<double>::pi * f / sr), sg = std::pow (10.0, gainDb / 40.0);
            return norm (1 + sg * K, sg * K - 1, 0, 1 + K / sg, K / sg - 1, 0);
        }
        static Biquad highShelf1 (double sr, double f, double gainDb)
        {
            const double K = std::tan (MathConstants<double>::pi * f / sr), sg = std::pow (10.0, gainDb / 40.0);
            return norm (sg + K, K - sg, 0, 1.0 / sg + K, K - 1.0 / sg, 0);
        }
        static Biquad pass2 (double sr, double f, double q, bool high)
        {
            const double w = MathConstants<double>::twoPi * f / sr, cs = std::cos (w), al = std::sin (w) / (2.0 * q);
            if (high) return norm ((1 + cs) / 2, -(1 + cs), (1 + cs) / 2, 1 + al, -2 * cs, 1 - al);
            return norm ((1 - cs) / 2, 1 - cs, (1 - cs) / 2, 1 + al, -2 * cs, 1 - al);
        }
        static Biquad pass1 (double sr, double f, bool high)
        {
            const double K = std::tan (MathConstants<double>::pi * f / sr);
            if (high) return norm (1, -1, 0, 1 + K, K - 1, 0);
            return norm (K, K, 0, 1 + K, K - 1, 0);
        }
        static Biquad shelfAlpha (double sr, double f, double gainDb, double al, bool low)
        {
            const double A = std::pow (10.0, gainDb / 40.0), w = MathConstants<double>::twoPi * f / sr, cs = std::cos (w), sA = 2 * std::sqrt (A) * al;
            if (low)
                return norm (A * ((A + 1) - (A - 1) * cs + sA), 2 * A * ((A - 1) - (A + 1) * cs), A * ((A + 1) - (A - 1) * cs - sA),
                             (A + 1) + (A - 1) * cs + sA, -2 * ((A - 1) + (A + 1) * cs), (A + 1) + (A - 1) * cs - sA);
            return norm (A * ((A + 1) + (A - 1) * cs + sA), -2 * A * ((A - 1) + (A + 1) * cs), A * ((A + 1) + (A - 1) * cs - sA),
                         (A + 1) - (A - 1) * cs + sA, 2 * ((A - 1) - (A + 1) * cs), (A + 1) - (A - 1) * cs - sA);
        }
        static double alphaQ (double sr, double f, double q) { return std::sin (MathConstants<double>::twoPi * f / sr) / (2.0 * jmax (0.001, q)); }
        static double alphaS (double sr, double f, double gainDb, double S)
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            return std::sin (MathConstants<double>::twoPi * f / sr) / 2.0 * std::sqrt (jmax (0.0, (A + 1.0 / A) * (1.0 / S - 1.0) + 2.0));
        }
        static Biquad bandPass (double sr, double f, double q)
        {
            const double w = MathConstants<double>::twoPi * f / sr, cs = std::cos (w), al = std::sin (w) / (2.0 * q);
            return norm (al, 0, -al, 1 + al, -2 * cs, 1 - al);
        }
        static Biquad notch (double sr, double f, double q)
        {
            const double w = MathConstants<double>::twoPi * f / sr, cs = std::cos (w), al = std::sin (w) / (2.0 * q);
            return norm (1, -2 * cs, 1, 1 + al, -2 * cs, 1 - al);
        }
        static Biquad allPass (double sr, double f, double q)
        {
            const double w = MathConstants<double>::twoPi * f / sr, cs = std::cos (w), al = std::sin (w) / (2.0 * q);
            return norm (1 - al, -2 * cs, 1 + al, 1 + al, -2 * cs, 1 - al);
        }

        static void butterworth (std::vector<Biquad>& out, double sr, double f, int order, bool high)
        {
            for (int k = 0; k < order / 2; ++k)
                out.push_back (pass2 (sr, f, 1.0 / (2.0 * std::sin ((2 * k + 1) * MathConstants<double>::pi / (2.0 * order))), high));
            if (order % 2 == 1) out.push_back (pass1 (sr, f, high));
        }
    };

    class ParametricEQ : public EffectBase
    {
    public:
        static constexpr int numBands = 5;

        explicit ParametricEQ (const Info& i) : EffectBase (i)
        {
            const StringArray slopes { "6 dB", "12 dB", "18 dB", "24 dB", "30 dB", "36 dB", "42 dB", "48 dB" };
            hpOn    = addBool   ("hpOn", "Passa-alto attivo", false);
            hpFreq  = addFloat  ("hpFreq", "Passa-alto frequenza", 20.0f, 22050.0f, 80.0f, "Hz", 0, 1000.0f);
            hpSlope = addChoice ("hpSlope", "Passa-alto pendenza", slopes, 7);
            lsOn    = addBool   ("lsOn", "Low shelf attivo", true);
            lsFreq  = addFloat  ("lsFreq", "Low shelf frequenza", 20.0f, 22050.0f, 130.0f, "Hz", 0, 1000.0f);
            lsGain  = addFloat  ("lsGain", "Low shelf guadagno", -48.0f, 48.0f, 0.0f, "dB", 1);
            lsOrder = addChoice ("lsOrder", "Low shelf pendenza", { "6 dB", "12 dB" }, 1);

            const float defF[numBands] = { 130.0f, 130.0f, 130.0f, 5087.0f, 12000.0f };
            for (int b = 0; b < numBands; ++b)
            {
                const String n (b + 1);
                bOn[b]    = addBool  ("b" + n + "On", "Banda " + n + " attiva", false);
                bFreq[b]  = addFloat ("b" + n + "Freq", "Banda " + n + " frequenza", 20.0f, 22050.0f, defF[b], "Hz", 0, 1000.0f);
                bGain[b]  = addFloat ("b" + n + "Gain", "Banda " + n + " guadagno", -48.0f, 48.0f, 0.0f, "dB", 1);
                bQ[b]     = addFloat ("b" + n + "Q", "Banda " + n + " Q", 0.05f, 100.0f, 2.0f, "", 2, 2.0f);
                bWidth[b] = addFloat ("b" + n + "Width", "Banda " + n + " larghezza", 1.0f, 10000.0f, 65.0f, "Hz", 1, 300.0f);
            }

            hsOn    = addBool   ("hsOn", "High shelf attivo", true);
            hsFreq  = addFloat  ("hsFreq", "High shelf frequenza", 20.0f, 22050.0f, 18000.0f, "Hz", 0, 1000.0f);
            hsGain  = addFloat  ("hsGain", "High shelf guadagno", -48.0f, 48.0f, 0.0f, "dB", 1);
            hsOrder = addChoice ("hsOrder", "High shelf pendenza", { "6 dB", "12 dB" }, 0);
            lpOn    = addBool   ("lpOn", "Passa-basso attivo", false);
            lpFreq  = addFloat  ("lpFreq", "Passa-basso frequenza", 20.0f, 22050.0f, 18000.0f, "Hz", 0, 1000.0f);
            lpSlope = addChoice ("lpSlope", "Passa-basso pendenza", slopes, 3);

            masterGain = addFloat ("gain", "Guadagno", -80.0f, 40.0f, 0.0f, "dB", 1);
            constQ     = addBool  ("constQ", "Costante: Q (altrimenti larghezza)", true);
            // ultraQuiet: solo per compatibilita' con Audition (letto e riscritto nei .sesx), il DSP non lo usa:
            // i filtri sono gia' calcolati in doppia precisione
            ultraQuiet = addBool  ("ultraQuiet", "Ultrasilenzioso", true);
            range30    = addBool  ("range30", "Intervallo grafico 30 dB", true);
        }

        /** Progetta tutti i filtri con i valori attuali (usata anche dall'interfaccia per disegnare la curva). */
        std::vector<Biquad> design (double sr) const
        {
            std::vector<Biquad> f;
            design (sr, f);
            return f;
        }

        void design (double sr, std::vector<Biquad>& f) const
        {
            f.clear();
            const double nyq = sr * 0.49;
            auto fr = [nyq] (AudioParameterFloat* p) { return jlimit (10.0, nyq, (double) p->get()); };
            if (hpOn->get()) Biquad::butterworth (f, sr, fr (hpFreq), hpSlope->getIndex() + 1, true);
            if (lsOn->get() && lsGain->get() != 0.0f)
                f.push_back (lsOrder->getIndex() == 1 ? Biquad::lowShelf2 (sr, fr (lsFreq), lsGain->get()) : Biquad::lowShelf1 (sr, fr (lsFreq), lsGain->get()));
            for (int b = 0; b < numBands; ++b)
                if (bOn[b]->get() && bGain[b]->get() != 0.0f)
                    f.push_back (Biquad::peak (sr, fr (bFreq[b]), bandQ (b), bGain[b]->get()));
            if (hsOn->get() && hsGain->get() != 0.0f)
                f.push_back (hsOrder->getIndex() == 1 ? Biquad::highShelf2 (sr, fr (hsFreq), hsGain->get()) : Biquad::highShelf1 (sr, fr (hsFreq), hsGain->get()));
            if (lpOn->get()) Biquad::butterworth (f, sr, fr (lpFreq), lpSlope->getIndex() + 1, false);
        }

        double bandQ (int b) const
        {
            return constQ->get() ? (double) bQ[b]->get() : jmax (0.05, (double) bFreq[b]->get() / jmax (1.0f, bWidth[b]->get()));
        }

        void prepareToPlay (double sr, int bs) override
        {
            sampleRate = sr;
            lastSnapshot.assign ((size_t) getParameters().size(), -1.0f);
            sections.reserve (16);
            fadeBuf.setSize (2, jmax (4096, bs));
            for (auto& s : state) std::fill (std::begin (s), std::end (s), 0.0);
            slotOn.fill (false);
            numActive = 0;
            curGain = prevGain = 1.0;
            fadePos = -1;
            hasRun = false;
        }

        void processFx (AudioBuffer<float>& b, MidiBuffer&) override
        {
            const int nc = jmin (2, b.getNumChannels()), n = b.getNumSamples();

            // ricalcola i filtri solo se un parametro è cambiato (nessuna allocazione nel thread audio). Durante una
            // dissolvenza si aspetta che finisca: la modifica successiva parte da un punto stabile
            bool changed = false;
            if (fadePos < 0)
            {
                auto& ps = getParameters();
                for (int k = 0; k < ps.size() && k < (int) lastSnapshot.size(); ++k)
                {
                    // ultraQuiet e range30 non entrano nei filtri (compatibilita' Audition / grafico): niente ricalcolo
                    const auto* prm = ps.getUnchecked (k);
                    if (prm == ultraQuiet || prm == range30) continue;
                    const float v = prm->getValue();
                    if (v != lastSnapshot[(size_t) k]) { lastSnapshot[(size_t) k] = v; changed = true; }
                }
            }

            // a ogni modifica suonano insieme la catena vecchia e la nuova in dissolvenza per 15 ms, con qualsiasi
            // buffer: con la dissolvenza lunga un blocco, a 64 campioni (1,3 ms) si sentiva un click
            if (changed)
            {
                if (hasRun)
                {
                    prevCount = numActive;
                    for (int a = 0; a < numActive; ++a) { prevIdx[a] = activeIdx[a]; prevQ[a] = slots[(size_t) activeIdx[a]]; }
                    std::memcpy (prevState, state, sizeof (state));
                    prevGain = curGain;
                    fadeLen = jmax (32, (int) std::lround (0.015 * sampleRate));
                    fadePos = 0;
                }
                designSlots();
                curGain = fromDb (masterGain->get());
            }
            hasRun = true;
            if (fadePos < 0 && numActive == 0 && curGain == 1.0) return;   // EQ piatto: nessun calcolo

            for (int pos = 0; pos < n;)
            {
                const bool fade = fadePos >= 0;
                const int len = fade ? jmin (n - pos, fadeLen - fadePos, fadeBuf.getNumSamples()) : n - pos;
                for (int c = 0; c < nc; ++c)
                {
                    auto* d = b.getWritePointer (c, pos);
                    if (fade) fadeBuf.copyFrom (c, 0, d, len);
                    runChain (d, len, state[c], activeIdx, numActive, curGain);
                    if (fade)
                    {
                        runChain (fadeBuf.getWritePointer (c), len, prevState[c], prevIdx, prevCount, prevGain, prevQ);
                        const auto* o = fadeBuf.getReadPointer (c);
                        for (int i = 0; i < len; ++i)
                        {
                            const float t = 0.5f - 0.5f * std::cos (MathConstants<float>::pi * (float) (fadePos + i + 1) / (float) fadeLen);
                            d[i] = o[i] + t * (d[i] - o[i]);
                        }
                    }
                }
                if (fade && (fadePos += len) >= fadeLen) fadePos = -1;
                pos += len;
            }
            // protezione: uno stato non finito (NaN/inf) bloccherebbe il filtro per sempre
            for (int c = 0; c < nc; ++c)
            {
                if (! allFinite (state[c], 2 * maxFilters)) std::fill (std::begin (state[c]), std::end (state[c]), 0.0);
                if (! allFinite (prevState[c], 2 * maxFilters)) std::fill (std::begin (prevState[c]), std::end (prevState[c]), 0.0);
            }
        }

        // Audition: frequenze lineari 20..22050 Hz, guadagni ±48 dB, Q e larghezza = valore*10000,
        // pendenza = valore*60 dB/ottava, guadagno generale -80..+40 dB
        static double fToN (double f) { return (f - 20.0) / 22030.0; }
        static double nToF (double v) { return 20.0 + v * 22030.0; }

        bool readAudition (const XmlElement& comp) override
        {
            auto p = readParams (comp);
            if (p.empty()) return false;
            rememberNorm (p);
            auto has = [&] (int k) { return p.find (k) != p.end(); };
            auto v = [&] (int k) { return p[k]; };
            auto setF = [&] (AudioParameterFloat* prm, int k) { if (has (k)) setReal (*prm, (float) nToF (v (k))); };
            auto setG = [&] (AudioParameterFloat* prm, int k) { if (has (k)) setReal (*prm, (float) ((v (k) - 0.5) * 96.0)); };
            auto setB = [&] (AudioParameterBool* prm, int k) { if (has (k)) *prm = v (k) > 0.5; };
            auto setSlope = [&] (AudioParameterChoice* prm, int k) { if (has (k)) *prm = jlimit (0, 7, roundToInt (v (k) * 60.0 / 6.0) - 1); };

            setF (lsFreq, 0); setG (lsGain, 1); setF (hsFreq, 2); setG (hsGain, 3);
            for (int b = 0; b < numBands; ++b)
            {
                setF (bFreq[b], 4 + b * 4);
                if (has (5 + b * 4)) setReal (*bQ[b], (float) (v (5 + b * 4) * 10000.0));
                setG (bGain[b], 6 + b * 4);
                setB (bOn[b], 7 + b * 4);
                if (has (32 + b)) setReal (*bWidth[b], (float) (v (32 + b) * 10000.0));
            }
            if (has (24)) setReal (*masterGain, (float) (-80.0 + v (24) * 120.0));
            setB (constQ, 25);
            if (has (26)) *lsOrder = v (26) > 0.5 ? 1 : 0;
            if (has (27)) *hsOrder = v (27) > 0.5 ? 1 : 0;
            setB (ultraQuiet, 28); setB (lsOn, 29); setB (hsOn, 30);
            if (has (31)) extras.set ("origSampleRate", String (v (31), 12));
            setB (hpOn, 37); setF (hpFreq, 38); setSlope (hpSlope, 39);
            setB (lpOn, 40); setF (lpFreq, 41); setSlope (lpSlope, 42);
            if (has (43)) extras.set ("ignore", String (v (43)));
            setB (range30, 44);
            return true;
        }

        void writeAudition (XmlElement& comp) override
        {
            auto g = [] (AudioParameterFloat* p) { return p->get() / 96.0 + 0.5; };
            auto f = [] (AudioParameterFloat* p) { return fToN (p->get()); };
            auto b = [] (AudioParameterBool* p) { return p->get() ? 1.0 : 0.0; };
            writeP (comp, 0, "Frequenza Low Shelf", f (lsFreq));
            writeP (comp, 1, "Guadagno Low Shelf", g (lsGain));
            writeP (comp, 2, "Frequenza High Shelf", f (hsFreq));
            writeP (comp, 3, "Guadagno High Shelf", g (hsGain));
            for (int k = 0; k < numBands; ++k)
            {
                const String n (k + 1);
                writeP (comp, 4 + k * 4, "EQ - Frequenza centrale banda " + n, f (bFreq[k]));
                writeP (comp, 5 + k * 4, "EQ - Q banda " + n, bQ[k]->get() / 10000.0);
                writeP (comp, 6 + k * 4, "EQ - Guadagno banda " + n, g (bGain[k]));
                writeP (comp, 7 + k * 4, "EQ - Abilita banda " + n, b (bOn[k]));
            }
            writeP (comp, 24, "Guadagno", (masterGain->get() + 80.0) / 120.0);
            writeP (comp, 25, "Q costante", b (constQ));
            writeP (comp, 26, "Ordine filtro low-shelf", lsOrder->getIndex());
            writeP (comp, 27, "Ordine filtro high-shelf", hsOrder->getIndex());
            writeP (comp, 28, "Modalità ultrasilenziosa", b (ultraQuiet));
            writeP (comp, 29, "Abilita low-shelf", b (lsOn));
            writeP (comp, 30, "Abilita high-shelf", b (hsOn));
            writeP (comp, 31, "Frequenza campionamento originale",
                        extras.containsKey ("origSampleRate") ? extras["origSampleRate"].getDoubleValue() : 44100.0 / 192000.0);
            for (int k = 0; k < numBands; ++k)
                writeP (comp, 32 + k, "EQ - Larghezza banda " + String (k + 1), bWidth[k]->get() / 10000.0);
            writeP (comp, 37, "Attiva filtro passaggio alte", b (hpOn));
            writeP (comp, 38, "Frequenza taglio passaggio alte", f (hpFreq));
            writeP (comp, 39, "Inclinazione passaggio alte", (hpSlope->getIndex() + 1) * 6.0 / 60.0);
            writeP (comp, 40, "Attiva filtro passaggio basse", b (lpOn));
            writeP (comp, 41, "Frequenza taglio passaggio basse", f (lpFreq));
            writeP (comp, 42, "Inclinazione passaggio basse", (lpSlope->getIndex() + 1) * 6.0 / 60.0);
            writeP (comp, 43, "Ignora", extras["ignore"].getDoubleValue());
            writeP (comp, 44, "Intervallo grafico basso", b (range30));
        }

        AudioProcessorEditor* createEditor() override;

        AudioParameterBool *hpOn, *lsOn, *hsOn, *lpOn, *constQ, *ultraQuiet, *range30;
        AudioParameterFloat *hpFreq, *lsFreq, *lsGain, *hsFreq, *hsGain, *lpFreq, *masterGain;
        AudioParameterChoice *hpSlope, *lpSlope, *lsOrder, *hsOrder;
        AudioParameterBool* bOn[numBands];
        AudioParameterFloat *bFreq[numBands], *bGain[numBands], *bQ[numBands], *bWidth[numBands];

        double getSampleRateForUi() const { return sampleRate; }

    private:
        static constexpr int maxFilters = 20;
        // posizioni fisse dei filtri: ogni sezione conserva il proprio stato quando un'altra banda
        // si accende o si spegne (prima si azzerava tutto e si sentiva un click)
        static constexpr int hpBase = 0, lsSlot = 4, bandBase = 5, hsSlot = 10, lpBase = 11;

        void designSlots()
        {
            std::array<bool, maxFilters> on {};
            const double sr = sampleRate, nyq = sr * 0.49;
            auto fr = [nyq] (AudioParameterFloat* p) { return jlimit (10.0, nyq, (double) p->get()); };
            auto put = [&] (int base, int maxN)
            {
                for (int k = 0; k < (int) sections.size() && k < maxN; ++k) { slots[(size_t) (base + k)] = sections[(size_t) k]; on[(size_t) (base + k)] = true; }
            };
            if (hpOn->get()) { sections.clear(); Biquad::butterworth (sections, sr, fr (hpFreq), hpSlope->getIndex() + 1, true); put (hpBase, 4); }
            if (lsOn->get() && lsGain->get() != 0.0f)
            {
                slots[lsSlot] = lsOrder->getIndex() == 1 ? Biquad::lowShelf2 (sr, fr (lsFreq), lsGain->get()) : Biquad::lowShelf1 (sr, fr (lsFreq), lsGain->get());
                on[lsSlot] = true;
            }
            for (int b = 0; b < numBands; ++b)
                if (bOn[b]->get() && bGain[b]->get() != 0.0f)
                {
                    slots[(size_t) (bandBase + b)] = Biquad::peak (sr, fr (bFreq[b]), bandQ (b), bGain[b]->get());
                    on[(size_t) (bandBase + b)] = true;
                }
            if (hsOn->get() && hsGain->get() != 0.0f)
            {
                slots[hsSlot] = hsOrder->getIndex() == 1 ? Biquad::highShelf2 (sr, fr (hsFreq), hsGain->get()) : Biquad::highShelf1 (sr, fr (hsFreq), hsGain->get());
                on[hsSlot] = true;
            }
            if (lpOn->get()) { sections.clear(); Biquad::butterworth (sections, sr, fr (lpFreq), lpSlope->getIndex() + 1, false); put (lpBase, 4); }

            numActive = 0;
            for (int k = 0; k < maxFilters; ++k)
            {
                if (on[(size_t) k] && ! slotOn[(size_t) k])   // sezione appena accesa: parte da stato pulito
                    for (auto& s : state) s[2 * k] = s[2 * k + 1] = 0.0;
                slotOn[(size_t) k] = on[(size_t) k];
                if (on[(size_t) k]) activeIdx[numActive++] = k;
            }
        }

        /** Catena di biquad sulle sezioni attive. Stato e coefficienti vengono raccolti in array
            contigui per il ciclo interno (veloce come una catena senza buchi). */
        void runChain (float* d, int n, double* slotState, const int* idx, int count, double g, const Biquad* q = nullptr) const
        {
            if (count == 0)
            {
                if (g != 1.0) FloatVectorOperations::multiply (d, (float) g, n);
                return;
            }
            Biquad cq[maxFilters];
            double cs[maxFilters * 2];
            for (int a = 0; a < count; ++a)
            {
                cq[a] = q != nullptr ? q[a] : slots[(size_t) idx[a]];
                cs[2 * a] = slotState[2 * idx[a]]; cs[2 * a + 1] = slotState[2 * idx[a] + 1];
            }
            for (int i = 0; i < n; ++i)
            {
                double x = d[i];
                for (int a = 0; a < count; ++a)
                {
                    const auto& f = cq[a];
                    const double y = f.b0 * x + cs[2 * a];
                    cs[2 * a]     = f.b1 * x - f.a1 * y + cs[2 * a + 1];
                    cs[2 * a + 1] = f.b2 * x - f.a2 * y;
                    x = y;
                }
                d[i] = (float) (x * g);
            }
            for (int a = 0; a < count; ++a) { slotState[2 * idx[a]] = cs[2 * a]; slotState[2 * idx[a] + 1] = cs[2 * a + 1]; }
        }

        double sampleRate = 48000.0, curGain = 1.0, prevGain = 1.0;
        int fadePos = -1, fadeLen = 720;   // dissolvenza in corso (-1 = nessuna)
        bool hasRun = false;
        AudioBuffer<float> fadeBuf;
        Biquad prevQ[maxFilters];
        int prevIdx[maxFilters] {}, prevCount = 0;
        double prevState[2][maxFilters * 2] {};
        std::vector<Biquad> sections;
        std::array<Biquad, maxFilters> slots {};
        std::array<bool, maxFilters> slotOn {};
        int activeIdx[maxFilters] {};
        int numActive = 0;
        std::vector<float> lastSnapshot;
        double state[2][maxFilters * 2] {};
    };

#include "EqualizerAPO.h"
}   // namespace AuditionFx (i file seguenti lo riaprono da soli)
#include "BuiltinEffects.h"
#include "VoiceDereverb.h"
#include "NoiseReduction.h"
#include "DynamicBand.h"
#include "PitchCorrector.h"
#include "VoiceDeepener.h"
#include "VoiceRestore.h"
#include "AutoVocoder.h"
#include "RetroColor.h"
#include "LowControl.h"
#include "VoiceClean.h"
#include "TonalBalance.h"
#include "Glitch.h"
namespace AuditionFx
{

    //==============================================================================
    inline std::unique_ptr<AudioPluginInstance> create (const PluginDescription& d)
    {
        auto* info = findForDescription (d);
        if (info == nullptr) return nullptr;
        switch (info->kind)
        {
            case Kind::dynamics:     return std::make_unique<Dynamics> (*info);
            case Kind::parametricEQ: return std::make_unique<ParametricEQ> (*info);
            case Kind::compressor:   return std::make_unique<Compressor> (*info);
            case Kind::hardLimiter:  return std::make_unique<HardLimiter> (*info);
            case Kind::apoEQ:        return std::make_unique<ApoEQ> (*info);
            case Kind::wider:        return std::make_unique<StereoWider> (*info);
            case Kind::multiband:    return std::make_unique<MultibandCompressor> (*info);
            case Kind::deesser:      return std::make_unique<DeEsser> (*info);
            case Kind::denoise:      return std::make_unique<NoiseReduction> (*info);
            case Kind::deepener:     return std::make_unique<VoiceDeepener> (*info);
            case Kind::dynamicBand:  return std::make_unique<DynamicBand> (*info);
            case Kind::pitchCorrector: return std::make_unique<PitchCorrector> (*info);
            case Kind::voiceRestore:   return std::make_unique<VoiceRestore> (*info);
            case Kind::autoVocoder:    return std::make_unique<AutoVocoder> (*info);
            case Kind::retroColor:     return std::make_unique<RetroColor> (*info);
            case Kind::lowControl:     return std::make_unique<LowControl> (*info);
            case Kind::voiceClean:     return std::make_unique<VoiceClean> (*info);
            case Kind::tonalBalance:   return std::make_unique<TonalBalance> (*info);
            case Kind::dereverb:       return std::make_unique<VoiceDereverb> (*info);
            case Kind::glitch:         return std::make_unique<Glitch> (*info);
        }
        return nullptr;
    }
}

#include "PluginLook.h"
#include "AuditionEffectsEditors.h"
#include "BuiltinEffectsEditors.h"
#include "VoiceCleanEditor.h"
#include "TonalBalanceEditor.h"
#include "VoiceDereverbEditor.h"
#include "GlitchEditor.h"
