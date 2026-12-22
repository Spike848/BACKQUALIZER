#pragma once

#include <JuceHeader.h>
#include "AuditionEffects.h"
#include "ParallelTracks.h"
#include <cstring>
#if JUCE_WINDOWS && JUCE_MSVC
 #include <excpt.h>
 #include <malloc.h>
#endif

//==============================================================================
/** Identificativo unico (per l'annulla: un puntatore liberato potrebbe essere riusato, un numero no). */
inline int nextObjectUid() { static std::atomic<int> n { 0 }; return ++n; }

/** Un plugin (VST/VST3) inserito in una catena effetti. */
struct PluginSlot
{
    const int uid = nextObjectUid();
    std::unique_ptr<juce::AudioPluginInstance> instance;
    juce::PluginDescription description;
    std::atomic<bool> bypassed { false };
    int numIns = 2, numOuts = 2, numChannels = 2;
    bool soundsWithoutInput = false;   // strumento, plugin senza ingresso audio o generatore MIDI: suona anche senza ingresso (calcolato una volta)

    // tempo di calcolo: frazione media del tempo disponibile per blocco (0.1 = 10%), scritto dal thread audio
    std::atomic<float> cpuLoad { 0.0f }, cpuPeak { 0.0f };
    // blocchi in cui il plugin ha prodotto valori non validi (NaN/infinito): azzerati, letto dall'interfaccia
    std::atomic<int> nonFiniteCount { 0 };
    // il plugin ha causato un errore grave (es. accesso non valido) ed e' stato escluso.
    // Da quel momento non lo si chiama piu' (il suo stato interno puo' essere rovinato, anche i lock):
    // per salvare si usa l'ultimo stato buono, e alla fine l'oggetto non viene distrutto (si spreca un po' di memoria).
    std::atomic<bool> crashed { false };
    bool crashReported = false;   // solo message thread
    juce::MemoryBlock lastGoodState;

    /** Stato del plugin da salvare (message thread). Protetto: se il plugin va in crash si usa l'ultimo stato buono. */
    void getState (juce::MemoryBlock& mb);   // definita dopo PluginGuard

    /** releaseResources, ma non su un plugin andato in crash. */
    void release()
    {
        if (instance != nullptr && ! crashed.load()) instance->releaseResources();
    }

    PluginSlot() = default;
    PluginSlot (const PluginSlot&) = delete;
    ~PluginSlot()
    {
        if (crashed.load()) (void) instance.release();   // distruggerlo potrebbe bloccare o mandare in crash il programma
    }
};

//==============================================================================
namespace PluginGuard
{
   #if JUCE_WINDOWS && JUCE_MSVC
    // Funzioni senza oggetti C++ (requisito di __try): se il plugin va in crash (accesso a memoria non valida,
    // divisione per zero, eccezione C++ non gestita, ecc.) l'eccezione viene fermata qui e il programma continua;
    // il plugin viene escluso.
    // Limite: lo stato interno del plugin dopo il crash e' indefinito, per questo non viene piu' usato.

    /** Si ferma tutto; i punti di interruzione passano solo se c'e' un debugger (senza, chiuderebbero il programma). */
    static int filter (unsigned long code) noexcept
    {
        return (juce::juce_isRunningUnderDebugger() && (code == 0x80000003ul /* BREAKPOINT */ || code == 0x80000004ul /* SINGLE_STEP */))
                 ? 0 /* EXCEPTION_CONTINUE_SEARCH */ : 1 /* EXCEPTION_EXECUTE_HANDLER */;
    }

    /** Dopo uno stack overflow la pagina di guardia va ripristinata, altrimenti il prossimo chiude il programma. */
    static void recover (unsigned long code) noexcept
    {
        if (code == 0xC00000FDul /* EXCEPTION_STACK_OVERFLOW */) _resetstkoflw();
    }

    static void callProcess (juce::AudioProcessor* p, juce::AudioBuffer<float>* b, juce::MidiBuffer* m, bool* failed) noexcept
    {
        __try { p->processBlock (*b, *m); }
        __except (filter (_exception_code())) { *failed = true; recover (_exception_code()); }
    }

    static void callPrepare (juce::AudioProcessor* p, double sampleRate, int blockSize, bool* failed) noexcept
    {
        __try { p->prepareToPlay (sampleRate, blockSize); }
        __except (filter (_exception_code())) { *failed = true; recover (_exception_code()); }
    }

    static void callSetState (juce::AudioProcessor* p, const void* data, int size, bool* failed) noexcept
    {
        __try { p->setStateInformation (data, size); }
        __except (filter (_exception_code())) { *failed = true; recover (_exception_code()); }
    }

    static void callGetState (juce::AudioProcessor* p, juce::MemoryBlock* mb, bool* failed) noexcept
    {
        __try { p->getStateInformation (*mb); }
        __except (filter (_exception_code())) { *failed = true; recover (_exception_code()); }
    }

    /** Chiamata generica protetta: fn (ctx) contiene le chiamate al plugin (qui non ci possono essere oggetti C++). */
    static void callGuarded (void (*fn) (void*), void* ctx, bool* failed) noexcept
    {
        __try { fn (ctx); }
        __except (filter (_exception_code())) { *failed = true; recover (_exception_code()); }
    }
   #else
    static void callProcess (juce::AudioProcessor* p, juce::AudioBuffer<float>* b, juce::MidiBuffer* m, bool* failed) noexcept
    {
        try { p->processBlock (*b, *m); } catch (...) { *failed = true; }
    }

    static void callPrepare (juce::AudioProcessor* p, double sampleRate, int blockSize, bool* failed) noexcept
    {
        try { p->prepareToPlay (sampleRate, blockSize); } catch (...) { *failed = true; }
    }

    static void callSetState (juce::AudioProcessor* p, const void* data, int size, bool* failed) noexcept
    {
        try { p->setStateInformation (data, size); } catch (...) { *failed = true; }
    }

    static void callGetState (juce::AudioProcessor* p, juce::MemoryBlock* mb, bool* failed) noexcept
    {
        try { p->getStateInformation (*mb); } catch (...) { *failed = true; }
    }

    static void callGuarded (void (*fn) (void*), void* ctx, bool* failed) noexcept
    {
        try { fn (ctx); } catch (...) { *failed = true; }
    }
   #endif
}

/** Massimo atomico: il thread audio alza il valore, l'interfaccia lo legge e azzera con exchange (nessun aggiornamento perso). */
inline void atomicMax (std::atomic<float>& a, float v) noexcept
{
    auto cur = a.load (std::memory_order_relaxed);
    while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
}

inline void PluginSlot::getState (juce::MemoryBlock& mb)
{
    if (instance == nullptr) return;
    if (crashed.load()) { mb = lastGoodState; return; }
    bool failed = false;
    PluginGuard::callGetState (instance.get(), &mb, &failed);
    if (failed)
    {
        // il plugin si e' bloccato salvando: escluso dall'audio, si salva l'ultimo stato buono
        crashed = true;
        mb = lastGoodState;
        return;
    }
    lastGoodState = mb;
}

//==============================================================================
/** Un instradamento: dispositivo + canale (stereo = canale e canale+1). */
struct Route
{
    juce::String device;   // "" = dispositivo principale, "@master" = bus master (solo uscite traccia)
    int channel = -1;      // -1 = nessuno
    bool stereo = true;

    bool operator== (const Route& o) const { return device == o.device && channel == o.channel && stereo == o.stereo; }
};

//==============================================================================
/** Dispositivo audio aggiuntivo (es. cavo virtuale) collegato al motore tramite un buffer FIFO.
    I due dispositivi hanno orologi indipendenti: chi legge dal FIFO ricampiona di pochissimo
    (al massimo ±0,2%) per tenerne il riempimento fisso sul minimo. Cosi' la latenza resta bassa
    e costante e non servono salti di blocchi (click) quando gli orologi si allontanano. */
class AuxDevice : public juce::AudioIODeviceCallback
{
public:
    AuxDevice (const juce::String& deviceName, bool input)
        : name (deviceName), isInput (input)
    {
        fifoBuffer.setSize (2, fifoSize);
        scratch.setSize (2, 8192);
        lin.setSize (2, maxChunk * 2 + 64);
        tmp.setSize (1, 8192);
    }

    ~AuxDevice() override { close(); }

    juce::String open (juce::AudioIODeviceType& type, double sampleRate, int blockSize)
    {
        close();
        device.reset (type.createDevice (isInput ? juce::String() : name, isInput ? name : juce::String()));
        if (device == nullptr)
            return "dispositivo non trovato";

        juce::BigInteger ch;
        ch.setRange (0, 2, true);
        auto err = device->open (isInput ? ch : juce::BigInteger(), isInput ? juce::BigInteger() : ch, sampleRate, blockSize);
        if (err.isEmpty() && std::abs (device->getCurrentSampleRate() - sampleRate) > 1.0)
            err = "frequenza di campionamento diversa (" + juce::String (device->getCurrentSampleRate()) + " Hz)";
        if (err.isNotEmpty())
        {
            device->close();
            device.reset();
            return err;
        }

        const int devBlock = device->getCurrentBufferSizeSamples();
        tmp.setSize (1, juce::jmax (8192, devBlock), false, false, true);
        configure (sampleRate, blockSize, devBlock);
        device->start (this);
        return {};
    }

    void close()
    {
        if (device != nullptr)
        {
            device->stop();
            device->close();
            device.reset();
        }
    }

    /** Aperto e ancora in funzione (un dispositivo scollegato smette di suonare e va riaperto). */
    bool isOpen() const { return device != nullptr && device->isPlaying(); }

    /** Azzera il FIFO e fissa il riempimento obiettivo (chiamata da open, o dall'autotest senza dispositivo). */
    void configure (double sampleRate, int mainBlock, int devBlock)
    {
        rate = sampleRate;
        // i due lati scrivono e leggono a blocchi di dimensioni diverse: serve almeno la somma dei due
        minTarget = mainBlock + devBlock + 64;
        maxTarget = juce::jmin (minTarget * 4, fifoSize - 1 - 2 * maxChunk);   // mai oltre la capacita' del FIFO
        minTarget = juce::jmin (minTarget, maxTarget);
        target = minTarget;
        fifo.reset();
        primedConsumer = false;
        samplesInWindow = 0;
        windowMinSlack = std::numeric_limits<int>::max();
    }

    // ---- lato motore (thread audio principale) ----
    void pushFromMain (int n)   // uscita: manda scratch al dispositivo
    {
        write (scratch.getReadPointer (0), scratch.getReadPointer (1), juce::jmin (n, fifo.getFreeSpace()));
    }

    void pullToMain (int n)     // ingresso: riempie scratch dal dispositivo
    {
        consume (scratch.getWritePointer (0), scratch.getWritePointer (1), n);
    }

    // ---- lato dispositivo aggiuntivo ----
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut,
                                           int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int i = 0; i < numOut; ++i)
            if (out[i] != nullptr) juce::FloatVectorOperations::clear (out[i], n);

        if (isInput)
        {
            if (numIn <= 0 || in[0] == nullptr) return;
            const float* r = (numIn > 1 && in[1] != nullptr) ? in[1] : in[0];
            write (in[0], r, juce::jmin (n, fifo.getFreeSpace()));
            return;
        }

        float* l = numOut > 0 ? out[0] : nullptr;
        float* r = numOut > 1 ? out[1] : nullptr;
        if (l == nullptr) return;
        if (r != nullptr)
        {
            consume (l, r, n);
        }
        else
        {
            n = juce::jmin (n, tmp.getNumSamples());
            consume (l, tmp.getWritePointer (0), n);
            juce::FloatVectorOperations::add (l, tmp.getReadPointer (0), n);
            juce::FloatVectorOperations::multiply (l, 0.5f, n);
        }
    }

    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

    const juce::String name;
    const bool isInput;
    juce::AudioBuffer<float> scratch;   // usato solo dal thread audio principale

private:
    void write (const float* l, const float* r, int n)
    {
        if (n <= 0) return;
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) { fifoBuffer.copyFrom (0, s1, l, n1); fifoBuffer.copyFrom (1, s1, r, n1); }
        if (n2 > 0) { fifoBuffer.copyFrom (0, s2, l + n1, n2); fifoBuffer.copyFrom (1, s2, r + n1, n2); }
        fifo.finishedWrite (n1 + n2);
    }

    /** Lato consumatore: produce n campioni ricampionando leggermente per seguire l'orologio dell'altro lato. */
    void consume (float* l, float* r, int n)
    {
        for (int done = 0; done < n;)
        {
            const int k = juce::jmin (maxChunk, n - done);
            if (! consumeChunk (l + done, r + done, k))
            {
                juce::FloatVectorOperations::clear (l + done, n - done);
                juce::FloatVectorOperations::clear (r + done, n - done);
                return;
            }
            done += k;
        }
    }

    bool consumeChunk (float* l, float* r, int n)
    {
        int ready = fifo.getNumReady();

        if (! primedConsumer)
        {
            if (ready < target) return false;
            primedConsumer = true;
            interp[0].reset(); interp[1].reset();
            avgFill = (double) target;
            if (ready > target) { fifo.finishedRead (ready - target); ready = target; }   // si parte gia' alla latenza minima
        }

        // stallo di uno dei due lati: il ricampionamento (max 0,2%) smaltirebbe l'eccesso in minuti,
        // quindi oltre il doppio dell'obiettivo si scarta subito (sempre sotto la capacita' del FIFO)
        if (ready > target && ready > juce::jmin (target + juce::jmax (2048, target), fifoSize - 1 - maxChunk))
        {
            fifo.finishedRead (ready - target);
            ready = target;
            avgFill = (double) target;
        }

        // regolatore proporzionale sul riempimento medio (costante di tempo ~0,5 s)
        const double alpha = juce::jmin (1.0, (double) n / (0.5 * rate));
        avgFill += ((double) ready - avgFill) * alpha;
        ratio = 1.0 + juce::jlimit (-maxDeviation, maxDeviation, (avgFill - (double) target) * gainPerSample);

        const int need = (int) std::ceil ((double) n * ratio) + 4;
        if (ready < need)
        {
            underrun();
            return false;
        }

        int s1, n1, s2, n2;
        fifo.prepareToRead (need, s1, n1, s2, n2);
        for (int c = 0; c < 2; ++c)
        {
            auto* dst = lin.getWritePointer (c);
            if (n1 > 0) juce::FloatVectorOperations::copy (dst, fifoBuffer.getReadPointer (c, s1), n1);
            if (n2 > 0) juce::FloatVectorOperations::copy (dst + n1, fifoBuffer.getReadPointer (c, s2), n2);
        }
        const int used = interp[0].process (ratio, lin.getReadPointer (0), l, n, need, 0);
        interp[1].process (ratio, lin.getReadPointer (1), r, n, need, 0);
        fifo.finishedRead (juce::jlimit (0, need, used));

        // ogni 10 s: se il margine minimo visto e' stato ampio, riavvicina l'obiettivo al minimo,
        // ma solo di quanto il margine lo permette (cosi' non si rischia un nuovo underrun)
        windowMinSlack = juce::jmin (windowMinSlack, ready - need);
        samplesInWindow += n;
        if (samplesInWindow > (int) (10.0 * rate))
        {
            if (windowMinSlack > 128 && target > minTarget)
                target = juce::jmax (minTarget, target - juce::jmin (64, (windowMinSlack - 96) / 2));
            samplesInWindow = 0;
            windowMinSlack = std::numeric_limits<int>::max();
        }
        return true;
    }

    static constexpr int fifoSize = 32768;
    static constexpr int maxChunk = 4096;
    static constexpr double maxDeviation = 0.002;    // ±2000 ppm: molto oltre la deriva tipica, inudibile
    static constexpr double gainPerSample = 4.0e-6;  // 100 campioni di scarto -> 400 ppm di correzione
    juce::AbstractFifo fifo { fifoSize };
    juce::AudioBuffer<float> fifoBuffer, lin, tmp;
    juce::LagrangeInterpolator interp[2];
    std::unique_ptr<juce::AudioIODevice> device;
    double rate = 48000.0;

    // stato del consumatore: toccato solo dal thread che legge dal FIFO
    int target = 1024, minTarget = 1024, maxTarget = 4096, samplesInWindow = 0, windowMinSlack = 0;
    double avgFill = 0.0, ratio = 1.0;
    void underrun() { primedConsumer = false; samplesInWindow = 0; windowMinSlack = std::numeric_limits<int>::max(); target = juce::jmin (maxTarget, target + 64); }
    bool primedConsumer = false;

    JUCE_DECLARE_NON_COPYABLE (AuxDevice)
};

//==============================================================================
/** Una traccia: ingresso live -> catena VST -> fader/pan -> master. */
struct Track
{
    explicit Track (bool master = false) : isMaster (master) {}

    const bool isMaster;
    const int uid = nextObjectUid();
    juce::String name;
    bool fxExpanded = false;   // solo interfaccia: elenco effetti aperto
    juce::Colour colour { 0xff2fb5a0 };

    // instradamento scelto (message thread, salvato nel progetto)
    Route inRoute  { "", -1, false };
    Route outRoute { "@master", 0, true };

    // instradamento risolto (letto dal thread audio, scritto sotto il lock dell'engine)
    enum OutKind { OutNone, OutMaster, OutMain, OutAux };
    int inCh = -1;  bool inStereo = false;  AuxDevice* inAux = nullptr;
    int outKind = OutMaster;  int outCh = 0;  bool outStereo = true;  AuxDevice* outAux = nullptr;

    std::atomic<bool>  monoToStereo { false };   // somma L+R e manda su entrambe le orecchie
    std::atomic<float> gainDb       { 0.0f };
    std::atomic<float> pan          { 0.0f };
    std::atomic<bool>  mute         { false };
    std::atomic<bool>  loading      { false };   // plugin ancora in caricamento: la traccia resta muta
    std::atomic<bool>  asleep       { false };   // ingresso e uscita in silenzio da un po': plugin fermi (niente CPU)
    int silentRun = 0;                           // campioni consecutivi con ingresso e uscita in silenzio
    int sleepProbe = 0;                          // in pausa: campioni dall'ultimo blocco di controllo
    std::atomic<bool>  solo         { false };

    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
    // energia accumulata dall'ultima lettura dell'interfaccia (per il valore RMS dei meter)
    std::atomic<float> energyL { 0.0f }, energyR { 0.0f };
    std::atomic<int>   energySamples { 0 };

    // modificato solo dal message thread sotto il lock dell'engine
    std::vector<std::unique_ptr<PluginSlot>> plugins;

    // cambio di preset: la catena vecchia continua a suonare sfumando per qualche decina di ms
    // (niente click); poi il message thread la libera (collectFinishedFades)
    std::vector<std::unique_ptr<PluginSlot>> fadingPlugins;
    juce::AudioBuffer<float> fadeBuffer;
    std::atomic<int> fadeLeft { 0 };
    int fadeLength = 1;

    // elaborazione su piu' core (solo thread audio)
    juce::MidiBuffer midi;          // ogni traccia ha il suo: le tracce possono girare in parallelo
    bool routeThisBlock = false;    // la traccia va sommata alle uscite in questo blocco
    juce::int64 costTicks = 0;      // tempo dell'ultimo blocco (per decidere se dividere il lavoro)

    // preset della libreria comune caricato ora su questa traccia (nome del file .bmfx, vuoto = nessuno)
    juce::String activePreset;
    bool presetIncomplete = false;   // qualche plugin del preset non si e' caricato: non sovrascriverlo
    // preset salvati dentro progetti vecchi: al caricamento vengono spostati nella libreria
    struct ChainPreset { juce::String name; std::unique_ptr<juce::XmlElement> chain; };
    std::vector<ChainPreset> legacyPresets;

    // stato usato solo dal thread audio
    juce::AudioBuffer<float> buffer;
    float lastGainL = 0.0f, lastGainR = 0.0f;
    int flushSamplesLeft = 0, quietSamples = 0;   // traccia muta: svuotamento delle code dei plugin
};

//==============================================================================
/** Registrazione di diagnosi di una traccia (20 s): ingresso della catena, uscita del primo effetto attivo e uscita
    della catena, piu' la dimensione di ogni blocco. Memoria preparata dal message thread; il thread audio scrive
    soltanto finche' c'e' spazio, poi il message thread salva i file (vedi MainComponent). */
struct DiagRecorder
{
    static constexpr int seconds = 20, maxBlocks = 100000;
    std::vector<float> ch[6];
    std::vector<int> blocks;
    std::atomic<int> uid { -1 }, pos { 0 }, numBlocks { 0 }, fadeBlocks { 0 }, sleepBlocks { 0 };
    int length = 0;
    double sampleRate = 48000.0;
    void start (int trackUid, double sr)
    {
        uid = -1;
        sampleRate = sr;
        length = (int) (sr * seconds);
        for (auto& c : ch) c.assign ((size_t) length, 0.0f);
        blocks.assign ((size_t) maxBlocks, 0);
        pos = 0; numBlocks = 0; fadeBlocks = 0; sleepBlocks = 0;
        uid = trackUid;
    }
    bool active (int trackUid) const noexcept { return uid.load (std::memory_order_acquire) == trackUid && pos.load (std::memory_order_relaxed) < length; }
    bool finished() const noexcept { return uid.load() >= 0 && pos.load() >= length; }
    /** k = 0 ingresso, 1 dopo il primo effetto, 2 uscita; la posizione avanza con k = 2. */
    void write (int k, const juce::AudioBuffer<float>& b, int n) noexcept
    {
        const int p = pos.load (std::memory_order_relaxed);
        const int m = juce::jmin (n, length - p);
        if (m <= 0) return;
        for (int c = 0; c < 2; ++c) std::memcpy (ch[(size_t) (2 * k + c)].data() + p, b.getReadPointer (c), sizeof (float) * (size_t) m);
        if (k == 2)
        {
            const int nb = numBlocks.load (std::memory_order_relaxed);
            if (nb < maxBlocks) { blocks[(size_t) nb] = n; numBlocks.store (nb + 1, std::memory_order_relaxed); }
            pos.store (p + m, std::memory_order_release);
        }
    }
};

//==============================================================================
/** Presa per l'analizzatore: il thread audio copia qui (in mono) l'uscita della traccia scelta dall'interfaccia.
    Un solo scrittore (la traccia con uid uguale); l'interfaccia legge gli ultimi campioni senza lock (solo grafica). */
struct AnalysisTap
{
    static constexpr int size = 16384, mask = size - 1;
    float buf[size] {};
    std::atomic<uint32_t> write { 0 };   // senza segno: il giro dopo ore di funzionamento e' definito
    std::atomic<int> uid { -1 };
    void push (const juce::AudioBuffer<float>& b, int n) noexcept
    {
        const uint32_t w = write.load (std::memory_order_relaxed);
        const float* l = b.getReadPointer (0);
        const float* r = b.getNumChannels() > 1 ? b.getReadPointer (1) : l;
        for (int i = 0; i < n; ++i) buf[(w + (uint32_t) i) & mask] = 0.5f * (l[i] + r[i]);
        write.store (w + (uint32_t) n, std::memory_order_release);
    }
    /** Copia gli ultimi campioni; restituisce l'indice di scrittura (se non si muove la traccia e' ferma/muta). */
    uint32_t copyLatest (float* dst, int count) const noexcept
    {
        const uint32_t w = write.load (std::memory_order_acquire);
        for (int i = 0; i < count; ++i) dst[i] = buf[(w - (uint32_t) count + (uint32_t) i) & mask];
        return w;
    }
};

class AudioEngine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int maxChannels = 16;
    static constexpr int maxDeviceChannels = 64;
    static constexpr int maxBlockSize = 4096;   // blocchi piu' grandi della scheda vengono divisi

    explicit AudioEngine (juce::AudioPluginFormatManager& fm) : formatManager (fm)
    {
        master = std::make_unique<Track> (true);
        master->name = "Master";
        master->outRoute = { "", 0, true };
        master->outKind = Track::OutMain;
        prepareTrack (*master);
        inMap.fill (-1);
        outMap.fill (-1);
    }

    ~AudioEngine() override
    {
        workers.stop();
        std::vector<std::unique_ptr<Track>> dead;
        {
            const juce::ScopedLock sl (lock);
            dead = std::move (tracks);
            tracks.clear();
        }
        for (auto& t : dead) releasePlugins (*t);
        releasePlugins (*master);
    }

    //==============================================================================
    Track& getMaster() noexcept                                   { return *master; }
    const Track& getMaster() const noexcept                       { return *master; }
    const std::vector<std::unique_ptr<Track>>& getTracks() const  { return tracks; }
    double getSampleRate() const noexcept                         { return sampleRate; }
    int getBlockSize() const noexcept                             { return blockSize; }

    std::atomic<float> lrMaxDiff { 0.0f };   // differenza massima |L-R| in uscita (per l'indicatore)
    std::atomic<float> lrPeak { 0.0f };
    static inline const juce::String masterBus { "@master" };
    std::atomic<int> testSamplesRemaining { 0 };   // click di test L/R

    Track* addTrack (const juce::String& name, juce::Colour colour)
    {
        auto t = std::make_unique<Track>();
        t->name = name;
        t->colour = colour;
        prepareTrack (*t);
        auto* raw = t.get();
        const juce::ScopedLock sl (lock);
        tracks.push_back (std::move (t));
        reserveJobs();
        return raw;
    }

    void removeTrack (Track* track)
    {
        std::unique_ptr<Track> dead;
        {
            const juce::ScopedLock sl (lock);
            for (auto it = tracks.begin(); it != tracks.end(); ++it)
            {
                if (it->get() == track)
                {
                    dead = std::move (*it);
                    tracks.erase (it);
                    break;
                }
            }
        }
        if (dead != nullptr)
            releasePlugins (*dead);
    }

    /** Toglie la traccia dal mix senza distruggerla (per "Annulla"): plugin e stato restano intatti. */
    std::unique_ptr<Track> detachTrack (Track* track, int& index)
    {
        std::unique_ptr<Track> t;
        {
            const juce::ScopedLock sl (lock);
            for (auto it = tracks.begin(); it != tracks.end(); ++it)
            {
                if (it->get() == track)
                {
                    index = (int) (it - tracks.begin());
                    t = std::move (*it);
                    tracks.erase (it);
                    clearResolvedRouting (*t);   // i dispositivi aggiuntivi possono sparire mentre e' staccata
                    break;
                }
            }
        }
        if (t != nullptr)
            releasePlugins (*t);   // fuori dal mix non servono risorse: insertTrack li riprepara
        return t;
    }

    /** Rimette una traccia staccata con detachTrack (riprepara i plugin: la scheda puo' essere cambiata). */
    Track* insertTrack (std::unique_ptr<Track> t, int index)
    {
        clearResolvedRouting (*t);   // resolveRouting la ricollega subito dopo
        prepareTrack (*t);
        for (auto& p : t->plugins)   // non ancora nel mix: niente lock
        {
            p->release();
            preparePlugin (*p);
        }
        auto* raw = t.get();
        const juce::ScopedLock sl (lock);
        tracks.insert (tracks.begin() + juce::jlimit (0, (int) tracks.size(), index), std::move (t));
        reserveJobs();
        return raw;
    }

    static void clearResolvedRouting (Track& t)
    {
        t.inAux = nullptr;
        t.outAux = nullptr;
        t.inCh = -1;
        t.outKind = Track::OutNone;
    }

    /** Distrugge una traccia staccata (fuori dal thread audio). */
    static void disposeTrack (std::unique_ptr<Track> t) { if (t != nullptr) releasePlugins (*t); }

    std::unique_ptr<PluginSlot> detachPlugin (Track& track, PluginSlot* slot, int& index)
    {
        std::unique_ptr<PluginSlot> s;
        {
            const juce::ScopedLock sl (lock);
            for (auto it = track.plugins.begin(); it != track.plugins.end(); ++it)
            {
                if (it->get() == slot)
                {
                    index = (int) (it - track.plugins.begin());
                    s = std::move (*it);
                    track.plugins.erase (it);
                    break;
                }
            }
        }
        if (s != nullptr)
            s->release();   // insertPlugin lo riprepara
        return s;
    }

    PluginSlot* insertPlugin (Track& track, std::unique_ptr<PluginSlot> s, int index)
    {
        s->release();          // non ancora nel mix: niente lock
        preparePlugin (*s);
        auto* raw = s.get();
        const juce::ScopedLock sl (lock);
        track.plugins.insert (track.plugins.begin() + juce::jlimit (0, (int) track.plugins.size(), index), std::move (s));
        return raw;
    }

    /** Sposta un effetto alla posizione indicata (trascinamento nell'elenco). */
    bool movePluginTo (Track& track, PluginSlot* slot, int newIndex)
    {
        const juce::ScopedLock sl (lock);
        for (size_t i = 0; i < track.plugins.size(); ++i)
        {
            if (track.plugins[i].get() == slot)
            {
                newIndex = juce::jlimit (0, (int) track.plugins.size() - 1, newIndex);
                if (newIndex == (int) i) return false;
                auto s = std::move (track.plugins[i]);
                track.plugins.erase (track.plugins.begin() + (long) i);
                track.plugins.insert (track.plugins.begin() + newIndex, std::move (s));
                return true;
            }
        }
        return false;
    }

    /** Sposta un effetto in un'altra catena (trascinamento su un'altra traccia o sul master), alla posizione indicata.
        Niente releaseResources/prepareToPlay: frequenza e blocco sono gli stessi per tutte le tracce. */
    bool movePluginToTrack (Track& from, PluginSlot* slot, Track& to, int index)
    {
        if (&from == &to) return movePluginTo (from, slot, index);
        const juce::ScopedLock sl (lock);
        for (auto it = from.plugins.begin(); it != from.plugins.end(); ++it)
        {
            if (it->get() == slot)
            {
                auto s = std::move (*it);
                from.plugins.erase (it);
                to.plugins.insert (to.plugins.begin() + juce::jlimit (0, (int) to.plugins.size(), index), std::move (s));
                // traccia d'arrivo muta e gia' svuotata: si svuota di nuovo, cosi' la coda dell'effetto
                // (audio della traccia di partenza) non riparte quando si toglie il mute
                to.flushSamplesLeft = (int) (10.0 * sampleRate);
                to.quietSamples = 0;
                return true;
            }
        }
        return false;
    }

    int indexOfTrack (const Track* t) const
    {
        for (size_t i = 0; i < tracks.size(); ++i) if (tracks[i].get() == t) return (int) i;
        return -1;
    }

    static int indexOfPlugin (const Track& t, const PluginSlot* s)
    {
        for (size_t i = 0; i < t.plugins.size(); ++i) if (t.plugins[i].get() == s) return (int) i;
        return -1;
    }

    bool moveTrackTo (Track* track, int newIndex)
    {
        const juce::ScopedLock sl (lock);
        const int i = indexOfTrack (track);
        if (i < 0) return false;
        newIndex = juce::jlimit (0, (int) tracks.size() - 1, newIndex);
        if (newIndex == i) return false;
        auto t = std::move (tracks[(size_t) i]);
        tracks.erase (tracks.begin() + i);
        tracks.insert (tracks.begin() + newIndex, std::move (t));
        return true;
    }

    void moveTrack (Track* track, int delta)
    {
        const juce::ScopedLock sl (lock);
        for (size_t i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i].get() == track)
            {
                auto j = (int) i + delta;
                if (j >= 0 && j < (int) tracks.size())
                    std::swap (tracks[i], tracks[(size_t) j]);
                return;
            }
        }
    }

    /** Applica l'instradamento risolto (dispositivi aggiuntivi già aperti). */
    void applyRouting (Track& t, AuxDevice* auxIn, AuxDevice* auxOut, bool inIsMain, bool outIsMain)
    {
        const juce::ScopedLock sl (lock);
        t.inAux = auxIn;
        t.inCh = (auxIn != nullptr || inIsMain) ? t.inRoute.channel : -1;
        t.inStereo = t.inRoute.stereo;

        t.outAux = auxOut;
        t.outCh = t.outRoute.channel;
        t.outStereo = t.outRoute.stereo;
        if (! t.isMaster && t.outRoute.device == masterBus) t.outKind = Track::OutMaster;
        else if (auxOut != nullptr)                        t.outKind = Track::OutAux;
        else if (outIsMain)                                t.outKind = Track::OutMain;
        else                                               t.outKind = Track::OutNone;
    }

    void setAuxDevices (std::vector<AuxDevice*> list)
    {
        const juce::ScopedLock sl (lock);
        auxDevices = std::move (list);
    }

    /** Rimuove tutte le tracce e i plugin del master, e azzera il master. */
    void clearAll()
    {
        std::vector<std::unique_ptr<Track>> dead;
        std::vector<std::unique_ptr<PluginSlot>> deadMaster, deadFading;
        {
            const juce::ScopedLock sl (lock);
            dead = std::move (tracks);
            tracks.clear();
            deadMaster = std::move (master->plugins);
            master->plugins.clear();
            deadFading = std::move (master->fadingPlugins);
            master->fadingPlugins.clear();
            master->fadeLeft = 0;
            // l'instradamento del master (uscita sulla scheda) resta: e' una scelta dell'impianto, non del progetto
        }
        for (auto& t : dead) releasePlugins (*t);
        for (auto& p : deadMaster) p->release();
        for (auto& p : deadFading) p->release();

        master->gainDb = 0.0f;
        master->pan = 0.0f;
        master->mute = false;
        master->solo = false;
        master->monoToStereo = false;
        master->loading = false;
        master->legacyPresets.clear();
        master->activePreset = {};
        master->presetIncomplete = false;
    }

    /** Sostituisce in un colpo solo tutta la catena di una traccia (niente buchi nell'audio). */
    void replacePlugins (Track& track, std::vector<std::unique_ptr<PluginSlot>> newPlugins, bool crossfade = true)
    {
        std::vector<std::unique_ptr<PluginSlot>> dead;
        {
            const juce::ScopedLock sl (lock);
            dead = std::move (track.fadingPlugins);   // un cambio precedente non ancora finito: si chiude subito
            track.fadingPlugins.clear();
            track.fadeLeft = 0;
            std::swap (track.plugins, newPlugins);    // newPlugins ora contiene la catena vecchia
            if (crossfade && track.fadeBuffer.getNumSamples() > 0)   // anche da/verso una catena vuota (segnale diretto)
            {
                track.fadingPlugins = std::move (newPlugins);
                track.fadeLength = juce::jmax (1, (int) (sampleRate * 0.06));   // 60 ms
                track.fadeLeft = track.fadeLength;
            }
            else
                for (auto& p : newPlugins) dead.push_back (std::move (p));
        }
        for (auto& p : dead)
            p->release();
    }

    /** Message thread: libera le catene vecchie la cui sfumata e' finita. */
    void collectFinishedFades()
    {
        auto collect = [this] (Track& t)
        {
            if (t.fadingPlugins.empty() || t.fadeLeft.load() > 0) return;
            std::vector<std::unique_ptr<PluginSlot>> dead;
            {
                const juce::ScopedLock sl (lock);
                dead = std::move (t.fadingPlugins);
                t.fadingPlugins.clear();
            }
            for (auto& p : dead)
                p->release();
        };
        for (auto& t : tracks) collect (*t);
        collect (*master);
    }

    //==============================================================================
    PluginSlot* addPlugin (Track& track, const juce::PluginDescription& desc, juce::String& error,
                           const juce::MemoryBlock* state = nullptr, bool bypassed = false, int insertIndex = -1,
                           const std::function<void (juce::AudioPluginInstance&, bool& crashed)>& beforeInsert = {})
    {
        std::unique_ptr<juce::AudioPluginInstance> instance = AuditionFx::create (desc);
        if (instance == nullptr)
            instance = formatManager.createPluginInstance (desc, sampleRate, blockSize, error);
        if (instance == nullptr)
        {
            if (error.isEmpty()) error = "Impossibile caricare il plugin";
            return nullptr;
        }

        configureBuses (*instance);
        instance->setRateAndBufferSizeDetails (sampleRate, blockSize);
        const bool hasState = state != nullptr && state->getSize() > 0;
        bool failed = false;
        PluginGuard::callPrepare (instance.get(), sampleRate, blockSize, &failed);
        if (! failed && hasState)
            PluginGuard::callSetState (instance.get(), state->getData(), (int) state->getSize(), &failed);
        // impostazioni extra (es. preset Audition) applicate prima che l'audio veda il plugin;
        // beforeInsert mette crashed = true se il plugin si blocca (le sue chiamate devono passare da PluginGuard)
        if (! failed && beforeInsert)
            beforeInsert (*instance, failed);
        if (failed)
        {
            (void) instance.release();   // distruggerlo potrebbe bloccare o mandare in crash il programma
            error = juce::String (u8"Il plugin si \u00e8 bloccato durante il caricamento");
            return nullptr;
        }

        auto slot = std::make_unique<PluginSlot>();
        slot->description = desc;
        slot->bypassed = bypassed;
        if (hasState)
            slot->lastGoodState = *state;   // un crash prima del primo salvataggio non perde le impostazioni
        updateChannelInfo (*slot, *instance);
        slot->instance = std::move (instance);

        auto* raw = slot.get();
        const juce::ScopedLock sl (lock);
        if (insertIndex < 0 || insertIndex > (int) track.plugins.size())
            track.plugins.push_back (std::move (slot));
        else
            track.plugins.insert (track.plugins.begin() + insertIndex, std::move (slot));
        return raw;
    }

    void removePlugin (Track& track, PluginSlot* slot)
    {
        std::unique_ptr<PluginSlot> dead;
        {
            const juce::ScopedLock sl (lock);
            for (auto it = track.plugins.begin(); it != track.plugins.end(); ++it)
            {
                if (it->get() == slot)
                {
                    dead = std::move (*it);
                    track.plugins.erase (it);
                    break;
                }
            }
        }
        if (dead != nullptr)
            dead->release();
    }

    void movePlugin (Track& track, PluginSlot* slot, int delta)
    {
        const juce::ScopedLock sl (lock);
        for (size_t i = 0; i < track.plugins.size(); ++i)
        {
            if (track.plugins[i].get() == slot)
            {
                auto j = (int) i + delta;
                if (j >= 0 && j < (int) track.plugins.size())
                    std::swap (track.plugins[i], track.plugins[(size_t) j]);
                return;
            }
        }
    }

    //==============================================================================
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        const juce::ScopedLock sl (lock);

        sampleRate = device->getCurrentSampleRate();
        blockSize  = juce::jlimit (16, maxBlockSize, device->getCurrentBufferSizeSamples());

        auto activeIn  = device->getActiveInputChannels();
        auto activeOut = device->getActiveOutputChannels();
        int ni = 0, no = 0;
        for (int c = 0; c < maxDeviceChannels; ++c)
        {
            inMap[(size_t) c]  = activeIn[c]  ? ni++ : -1;
            outMap[(size_t) c] = activeOut[c] ? no++ : -1;
        }

        auto prepareAll = [this] (Track& t)
        {
            prepareTrack (t);
            t.fadeLeft = 0;   // una dissolvenza in corso si chiude: la catena vecchia non e' preparata per il nuovo blocco
            for (auto& p : t.plugins)
            {
                p->release();
                preparePlugin (*p);   // aggiorna anche i canali (sotto il lock)
            }
        };

        for (auto& t : tracks) prepareAll (*t);
        prepareAll (*master);
        reserveJobs();
        parallelActive = false;
        startWorkers();
    }

    void audioDeviceStopped() override {}

    /** Solo per l'autotest: prepara l'engine senza un dispositivo reale. */
    void prepareForTest (double sr, int bs, int numIn, int numOut)
    {
        const juce::ScopedLock sl (lock);
        sampleRate = sr;
        blockSize = juce::jlimit (16, maxBlockSize, bs);
        for (int c = 0; c < maxDeviceChannels; ++c)
        {
            inMap[(size_t) c]  = c < numIn  ? c : -1;
            outMap[(size_t) c] = c < numOut ? c : -1;
        }
        for (auto& t : tracks) prepareTrack (*t);
        prepareTrack (*master);
        reserveJobs();
        parallelActive = false;
        startWorkers();
    }

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                           float* const* out, int numOut,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const auto callbackStart = juce::Time::getHighResolutionTicks();

        for (int i = 0; i < numOut; ++i)
            if (out[i] != nullptr)
                juce::FloatVectorOperations::clear (out[i], numSamples);

        const juce::ScopedLock sl (lock);
        // sovraccarico: il blocco ha richiesto piu' tempo di quanto dura (la scheda audio rischia un buco)
        struct OverloadCheck
        {
            AudioEngine& e; juce::int64 start; int n;
            ~OverloadCheck()
            {
                const double used = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
                const double avail = n / juce::jmax (1.0, e.sampleRate);
                const float ratio = (float) (used / avail);
                atomicMax (e.worstBlockLoad, ratio);
                if (ratio > 0.95f) { e.overloads.fetch_add (1); e.lastOverloadMs = juce::Time::getMillisecondCounter(); }
            }
        } overloadCheck { *this, callbackStart, numSamples };

        // processa in blocchi non più grandi di quanto dichiarato ai plugin
        const float* inPtrs[maxDeviceChannels] = {};
        float* outPtrs[maxDeviceChannels] = {};
        numIn  = juce::jmin (numIn, maxDeviceChannels);
        numOut = juce::jmin (numOut, maxDeviceChannels);

        for (int offset = 0; offset < numSamples;)
        {
            const int n = juce::jmin (blockSize, numSamples - offset);
            for (int i = 0; i < numIn; ++i)  inPtrs[i]  = in[i]  != nullptr ? in[i] + offset  : nullptr;
            for (int i = 0; i < numOut; ++i) outPtrs[i] = out[i] != nullptr ? out[i] + offset : nullptr;
            processChunk (inPtrs, numIn, outPtrs, numOut, n);
            offset += n;
        }
    }

    //==============================================================================
    /** Serializza lo stato (tracce, plugin con i loro preset, master). */
    std::unique_ptr<juce::XmlElement> createState() const
    {
        auto root = std::make_unique<juce::XmlElement> ("BACKMULTITRACK_LIVE");
        root->setAttribute ("version", 1);

        for (auto& t : tracks)
            root->addChildElement (trackToXml (*t, "TRACK"));

        root->addChildElement (trackToXml (*master, "MASTER"));
        return root;
    }

    using DescriptionResolver = std::function<juce::PluginDescription (const juce::PluginDescription&)>;

    /** Plugin da caricare dopo (avvio progressivo: la finestra compare subito, i plugin arrivano uno alla volta). */
    struct PendingPlugin
    {
        int trackUid = 0;
        juce::PluginDescription desc;
        juce::MemoryBlock state;
        bool bypassed = false;
    };

    /** Ricarica uno stato. Restituisce la lista di errori (plugin non trovati, ecc.). */
    juce::StringArray loadState (const juce::XmlElement& root, const DescriptionResolver& resolve,
                                 const std::function<juce::Colour (int)>& defaultColour,
                                 std::vector<PendingPlugin>* deferred = nullptr)
    {
        juce::StringArray errors;
        clearAll();
        deferTo = deferred;
        struct Reset { std::vector<PendingPlugin>*& p; ~Reset() { p = nullptr; } } reset { deferTo };


        int index = 0;
        for (auto* e : root.getChildWithTagNameIterator ("TRACK"))
        {
            auto* t = addTrack (e->getStringAttribute ("name", "Traccia"), defaultColour (index++));
            applyTrackXml (*t, *e, resolve, errors);
        }

        if (auto* m = root.getChildByName ("MASTER"))
        {
            applyTrackXml (*master, *m, resolve, errors);
            if (! m->hasAttribute ("outDev"))   // progetti vecchi
                master->outRoute = { "", root.getIntAttribute ("outputChannel", 0), root.getBoolAttribute ("outputStereo", true) };
        }

        return errors;
    }

private:
    //==============================================================================
    /** Una traccia: ingresso, effetti, mono, fader. Puo' girare su un thread di supporto: tocca solo la traccia. */
    void processTrack (Track& t)
    {
        const auto t0 = juce::Time::getHighResolutionTicks();
        t.routeThisBlock = false;
        processTrackBody (t, blockIn, blockNumIn, blockN, blockAnySolo);
        t.costTicks = juce::Time::getHighResolutionTicks() - t0;
    }

    void processTrackBody (Track& t, const float* const* in, int numIn, int n, bool anySolo)
    {
            auto& b = t.buffer;
            if (n > b.getNumSamples())
                return;

            b.clear (0, 0, n);
            b.clear (1, 0, n);

            // traccia muta (o esclusa dal solo) e gia' sfumata a zero: niente plugin, niente CPU.
            // Il blocco in cui la muti passa ancora dai plugin, cosi' la sfumata in uscita non fa click.
            const bool audible = ! t.mute.load() && ! t.loading.load() && (! anySolo || t.solo.load());
            if (! audible && t.lastGainL == 0.0f && t.lastGainR == 0.0f)
            {
                // i plugin ricevono silenzio finche' le loro code (riverberi, delay, look-ahead) non si
                // esauriscono: togliendo il mute non riparte un pezzo di audio vecchio. Poi niente CPU.
                t.fadeLeft = 0;   // traccia muta: la catena vecchia non serve piu'
                if (t.flushSamplesLeft > 0)
                {
                    processPlugins (t, n);
                    const float m = juce::jmax (b.getMagnitude (0, 0, n), b.getMagnitude (1, 0, n));
                    t.quietSamples = m < 1.0e-5f ? t.quietSamples + n : 0;
                    t.flushSamplesLeft = t.quietSamples >= (int) (0.25 * sampleRate) ? 0 : t.flushSamplesLeft - n;
                }
                return;
            }
            t.flushSamplesLeft = (int) (10.0 * sampleRate);
            t.quietSamples = 0;

            const int ch = t.inCh;
            if (ch >= 0)
            {
                const float* src0 = nullptr;
                const float* src1 = nullptr;
                if (t.inAux != nullptr)
                {
                    src0 = ch < 2 ? t.inAux->scratch.getReadPointer (ch) : nullptr;
                    src1 = (t.inStereo && ch + 1 < 2) ? t.inAux->scratch.getReadPointer (ch + 1) : nullptr;
                }
                else
                {
                    src0 = getInput (in, numIn, ch);
                    src1 = t.inStereo ? getInput (in, numIn, ch + 1) : nullptr;
                }

                if (src0 != nullptr) b.copyFrom (0, 0, src0, n);
                if (src1 != nullptr) b.copyFrom (1, 0, src1, n);
                else if (src0 != nullptr) b.copyFrom (1, 0, src0, n);

                // MONO: un microfono che entra da un solo lato arriva su entrambe le orecchie
                if (t.monoToStereo.load() && src0 != nullptr && src1 != nullptr)
                {
                    b.addFrom (0, 0, b, 1, 0, n);
                    b.copyFrom (1, 0, b, 0, 0, n);
                }
                // un NaN/infinito dalla scheda (o da un cavo virtuale) non deve bloccare i filtri dei plugin della traccia
                if (! allFinite (b, 2, n))
                {
                    b.clear (0, 0, n);
                    b.clear (1, 0, n);
                    outputNonFiniteCount.fetch_add (1, std::memory_order_relaxed);
                }
            }

            // sospensione: ingresso e uscita in silenzio da 2 secondi -> i plugin si fermano finche' non torna segnale.
            // Riprendono dallo stato in cui erano (silenzio), quindi il primo blocco con segnale e' elaborato normalmente.
            // Solo tracce con un ingresso vero e senza strumenti (che suonano anche senza ingresso).
            // Ingresso "silenzioso" = sotto -120 dBFS: anche un segnale debolissimo che la catena amplifica sveglia la traccia.
            constexpr float inSilence = 1.0e-6f, outSilence = 3.0e-5f;
            const bool sleepOn = sleepWhenSilent.load() && ! t.plugins.empty() && t.inCh >= 0 && ! hasInstrument (t);
            const float inPeak = sleepOn ? juce::jmax (b.getMagnitude (0, 0, n), b.getMagnitude (1, 0, n)) : 1.0f;
            if (sleepOn && inPeak < inSilence && t.asleep.load() && t.fadeLeft <= 0)
            {
                // ogni 250 ms la catena gira comunque un blocco: se un plugin produce suono da solo, la traccia si sveglia
                t.sleepProbe += n;
                if (t.sleepProbe < (int) (0.25 * sampleRate))
                {
                    if (diag.active (t.uid)) diag.sleepBlocks.fetch_add (1, std::memory_order_relaxed);
                    for (auto& s : t.plugins) s->cpuLoad = 0.0f;
                    b.clear (0, 0, n);
                    b.clear (1, 0, n);
                    applyFader (t, n, audible);
                    t.routeThisBlock = true;
                    return;
                }
                t.sleepProbe = 0;
            }

            const bool diagOn = diag.active (t.uid);
            if (diagOn) { diag.write (0, b, n); diag.write (1, b, n); if (t.fadeLeft.load() > 0) diag.fadeBlocks.fetch_add (1, std::memory_order_relaxed); }
            processWithFade (t, n, diagOn);
            if (diagOn) diag.write (2, b, n);

            if (sleepOn)
            {
                const float outPeak = juce::jmax (b.getMagnitude (0, 0, n), b.getMagnitude (1, 0, n));
                const bool quiet = inPeak < inSilence && outPeak < outSilence && t.fadeLeft <= 0;
                t.silentRun = quiet ? juce::jmin (t.silentRun + n, 1 << 30) : 0;
                t.asleep = t.silentRun >= (int) (2.0 * sampleRate);
                if (! t.asleep.load()) t.sleepProbe = 0;
            }
            else { t.silentRun = 0; t.asleep = false; }

            // MONO riguarda solo l'ingresso (sopra): gli effetti stereo della catena (allargamento, vocoder, riverberi...)
            // restano stereo come li vuole l'effetto
            applyFader (t, n, audible);
            t.routeThisBlock = true;
    }

    /** Strumenti e plugin senza ingresso audio suonano anche senza ingresso: quelle tracce non vanno mai in pausa. */
    static bool hasInstrument (const Track& t)
    {
        for (auto& s : t.plugins)
            if (s->soundsWithoutInput)
                return true;
        return false;
    }

    /** Tutte le tracce: su un core, oppure su piu' core quando il carico lo giustifica. */
    void processAllTracks (int n)
    {
        const int count = (int) tracks.size();
        const double blockTicks = (double) n / juce::jmax (1.0, sampleRate) * (double) juce::Time::getHighResolutionTicksPerSecond();
        juce::int64 total = 0;
        int heavy = 0;
        for (auto& t : tracks)
        {
            total += t->costTicks;
            if ((double) t->costTicks > blockTicks * 0.03) ++heavy;
        }
        // si divide il lavoro solo se conviene: almeno 2 tracce pesanti e un carico totale alto
        // (isteresi: si entra sopra il 25% del tempo del blocco, si esce sotto il 12%)
        const double load = (double) total / blockTicks;
        if (! parallelActive && heavy >= 2 && load > 0.25) parallelActive = true;
        else if (parallelActive && (heavy < 2 || load < 0.12)) parallelActive = false;
        if (multiCoreBackoff > 0) --multiCoreBackoff;

        if (! parallelActive || multiCoreBackoff > 0 || workers.numWorkers() == 0 || ! multiCoreEnabled.load() || count < 2)
        {
            for (auto& t : tracks) processTrack (*t);
            parallelBlocks = 0;
            return;
        }

        // le tracce piu' pesanti per prime: il lavoro si distribuisce meglio
        jobOrder.clear();
        for (auto& t : tracks) jobOrder.push_back (t.get());
        std::sort (jobOrder.begin(), jobOrder.end(), [] (const Track* a, const Track* b) { return a->costTicks > b->costTicks; });
        // attesa massima: durata del blocco + 2 ms, poi il thread audio fa lui il lavoro rimasto
        const auto maxWait = (juce::int64) (blockTicks + 0.002 * (double) juce::Time::getHighResolutionTicksPerSecond());
        const bool onTime = workers.run (count, [] (void* ctx, int i)
        {
            auto& e = *static_cast<AudioEngine*> (ctx);
            e.processTrack (*e.jobOrder[(size_t) i]);
        }, this, maxWait);
        if (onTime)
            ++parallelBlocks;
        else
        {
            // un thread di supporto era in ritardo: per un po' di blocchi tutto su un solo core
            parallelActive = false;
            multiCoreBackoff = 64;
            parallelBlocks = 0;
        }
    }

    // elaborazione su piu' core
    ParallelTracks workers;
    std::vector<Track*> jobOrder;
    bool parallelActive = false;
    int multiCoreBackoff = 0;   // blocchi ancora su un solo core dopo un ritardo dei thread di supporto
    const float* const* blockIn = nullptr;
    int blockNumIn = 0, blockN = 0;
    bool blockAnySolo = false;

    /** Spazio per l'ordine dei lavori (sotto il lock, mai nel thread audio): push_back non alloca mai nel blocco. */
    void reserveJobs()
    {
        if (jobOrder.capacity() < tracks.size())
            jobOrder.reserve (juce::jmax ((size_t) 64, tracks.size() * 2));
    }

    void startWorkers()
    {
        // core fisici meno quello del thread audio, al massimo 4 thread di supporto
        const int n = juce::jlimit (0, 4, juce::SystemStats::getNumPhysicalCpus() - 1);
        workers.start (n, sampleRate, blockSize);
    }

public:
    /** Blocchi audio che hanno richiesto piu' del 95% del tempo disponibile (probabili buchi nell'audio). */
    std::atomic<int> overloads { 0 };
    std::atomic<juce::uint32> lastOverloadMs { 0 };
    /** Blocco piu' pesante dall'ultima lettura (1.0 = tutto il tempo disponibile). */
    std::atomic<float> worstBlockLoad { 0.0f };

    /** Tracce in silenzio (ingresso e uscita) da 2 s: plugin sospesi finche' non torna il segnale. */
    std::atomic<bool> sleepWhenSilent { true };

    /** Se false tutte le tracce girano sul thread audio (impostazione "usa piu' core"). */
    std::atomic<bool> multiCoreEnabled { true };
    /** Blocchi consecutivi elaborati su piu' core (0 = un core): per la barra di stato. */
    std::atomic<int> parallelBlocks { 0 };
    int numWorkerThreads() const { return workers.numWorkers(); }

    /** Blocchi in cui l'ingresso del master conteneva valori non validi (NaN/infinito): azzerati. */
    std::atomic<int> masterNonFiniteCount { 0 };
    /** Blocchi di tracce con uscita diretta (non sul master) che contenevano valori non validi: azzerati. */
    std::atomic<int> outputNonFiniteCount { 0 };

private:
    void processChunk (const float* const* in, int numIn, float* const* out, int numOut, int n)
    {
        auto& mb = master->buffer;
        if (n > mb.getNumSamples() || n > maxBlockSize)   // non succede: il callback divide in blocchi <= blockSize
            return;

        // solo L/R: i canali in piu' li azzera processPlugins quando un plugin li usa
        mb.clear (0, 0, n);
        mb.clear (1, 0, n);

        for (auto* a : auxDevices)
        {
            if (a->isInput) a->pullToMain (n);
            else            a->scratch.clear (0, n);
        }

        bool anySolo = false;
        for (auto& t : tracks)
            anySolo = anySolo || t->solo.load();

        blockIn = in; blockNumIn = numIn; blockN = n; blockAnySolo = anySolo;
        processAllTracks (n);

        for (auto& tp : tracks)
        {
            if (! tp->routeThisBlock) continue;
            // uscita diretta alla scheda (o dispositivo aggiuntivo): stesso controllo del master,
            // un NaN/infinito dall'ingresso non deve arrivare alla scheda
            if (tp->outKind != Track::OutMaster && ! allFinite (tp->buffer, 2, n))
            {
                tp->buffer.clear (0, 0, n);
                tp->buffer.clear (1, 0, n);
                outputNonFiniteCount.fetch_add (1, std::memory_order_relaxed);
            }
            routeOutput (*tp, tp->buffer, out, numOut, n);
        }

        // un valore non valido arrivato fin qui (es. dall'ingresso) rovinerebbe i plugin del master: si azzera
        if (! allFinite (mb, 2, n))
        {
            mb.clear (0, 0, n);
            mb.clear (1, 0, n);
            masterNonFiniteCount.fetch_add (1, std::memory_order_relaxed);
        }

        processWithFade (*master, n);
        applyFader (*master, n, ! master->mute.load() && ! master->loading.load());

        // click di test: identico su L e R
        if (int remaining = testSamplesRemaining.load(); remaining > 0)
        {
            const int period = juce::jmax (1, (int) (sampleRate / 4.0));
            for (int i = 0; i < n; ++i)
            {
                const int pos = testPosition++;
                const int k = pos % period;
                if (k < 64)
                {
                    const float v = 0.5f * (1.0f - (float) k / 64.0f) * ((k & 1) ? -1.0f : 1.0f);
                    mb.addSample (0, i, v);
                    mb.addSample (1, i, v);
                }
            }
            // se l'interfaccia ha riavviato il test nel frattempo, il nuovo valore resta
            const int next = juce::jmax (0, remaining - n);
            if (testSamplesRemaining.compare_exchange_strong (remaining, next) && next == 0) testPosition = 0;
        }

        if (uiWatching.load (std::memory_order_relaxed))   // spia L/R della barra di stato
        {
            auto* l = mb.getReadPointer (0);
            auto* r = mb.getReadPointer (1);
            float d = 0.0f, p = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                d = juce::jmax (d, std::abs (l[i] - r[i]));
                p = juce::jmax (p, std::abs (l[i]), std::abs (r[i]));
            }
            if (! std::isfinite (d)) d = 0.0f;
            if (! std::isfinite (p)) p = 0.0f;
            atomicMax (lrMaxDiff, d);
            atomicMax (lrPeak, p);
        }

        routeOutput (*master, mb, out, numOut, n);

        for (auto* a : auxDevices)
            if (! a->isInput)
                a->pushFromMain (n);
    }

    void routeOutput (Track& t, juce::AudioBuffer<float>& b, float* const* out, int numOut, int n)
    {
        if (t.outKind == Track::OutMaster)
        {
            master->buffer.addFrom (0, 0, b, 0, 0, n);
            master->buffer.addFrom (1, 0, b, 1, 0, n);
            return;
        }

        float* o0 = nullptr;
        float* o1 = nullptr;
        if (t.outKind == Track::OutMain)
        {
            o0 = getOutput (out, numOut, t.outCh);
            o1 = t.outStereo ? getOutput (out, numOut, t.outCh + 1) : nullptr;
        }
        else if (t.outKind == Track::OutAux && t.outAux != nullptr)
        {
            auto& s = t.outAux->scratch;
            o0 = (t.outCh >= 0 && t.outCh < 2) ? s.getWritePointer (t.outCh) : nullptr;
            o1 = (t.outStereo && t.outCh + 1 < 2) ? s.getWritePointer (t.outCh + 1) : nullptr;
        }

        if (o0 != nullptr && o1 != nullptr)
        {
            juce::FloatVectorOperations::add (o0, b.getReadPointer (0), n);
            juce::FloatVectorOperations::add (o1, b.getReadPointer (1), n);
        }
        else if (o0 != nullptr)
        {
            juce::FloatVectorOperations::addWithMultiply (o0, b.getReadPointer (0), 0.5f, n);
            juce::FloatVectorOperations::addWithMultiply (o0, b.getReadPointer (1), 0.5f, n);
        }
    }

    const float* getInput (const float* const* in, int numIn, int absChannel) const noexcept
    {
        if (absChannel < 0 || absChannel >= maxDeviceChannels) return nullptr;
        auto idx = inMap[(size_t) absChannel];
        return (idx >= 0 && idx < numIn) ? in[idx] : nullptr;
    }

    float* getOutput (float* const* out, int numOut, int absChannel) const noexcept
    {
        if (absChannel < 0 || absChannel >= maxDeviceChannels) return nullptr;
        auto idx = outMap[(size_t) absChannel];
        return (idx >= 0 && idx < numOut) ? out[idx] : nullptr;
    }

    void processPlugins (Track& t, int n) { processChain (t.plugins, t.buffer, t.midi, n); }

    /** Catena nuova + catena vecchia in dissolvenza incrociata (dopo un cambio di preset). */
    void processWithFade (Track& t, int n, bool diagMid = false)
    {
        const int left = t.fadeLeft.load();
        if (left <= 0 || n > t.fadeBuffer.getNumSamples())
        {
            processChain (t.plugins, t.buffer, t.midi, n, diagMid);
            return;
        }
        auto& b = t.buffer;
        auto& f = t.fadeBuffer;
        f.copyFrom (0, 0, b, 0, 0, n);
        f.copyFrom (1, 0, b, 1, 0, n);
        processChain (t.fadingPlugins, f, t.midi, n);
        processChain (t.plugins, b, t.midi, n, diagMid);
        // curve lineari: le due catene ricevono lo stesso ingresso (segnali simili), cosi' il volume resta costante
        const float len = (float) t.fadeLength;
        for (int c = 0; c < 2; ++c)
        {
            auto* d = b.getWritePointer (c);
            auto* o = f.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                const float x = juce::jlimit (0.0f, 1.0f, 1.0f - (float) (left - i) / len);   // 0 -> 1
                d[i] = d[i] * x + o[i] * (1.0f - x);
            }
        }
        t.fadeLeft = juce::jmax (0, left - n);
    }

    void processChain (std::vector<std::unique_ptr<PluginSlot>>& chain, juce::AudioBuffer<float>& b, juce::MidiBuffer& midi, int n, bool diagMid = false)
    {
        bool firstDone = false;
        const double blockSeconds = n / juce::jmax (1.0, sampleRate);
        // media del carico con costante di tempo ~0,3 s, qualunque sia la durata del blocco
        const float cpuAlpha = (float) juce::jmin (1.0, blockSeconds / 0.3);
        // MIDI azzerato una volta per catena: l'uscita MIDI di un plugin arriva ai successivi
        // (clear non libera memoria: lo spazio riservato in prepareTrack resta)
        midi.clear();
        for (auto& s : chain)
        {
            if (s->bypassed.load() || s->instance == nullptr || s->crashed.load())
                continue;

            const int nch = s->numChannels;
            if (nch <= 0 || nch > b.getNumChannels())
                continue;

            auto& proc = *s->instance;
            const juce::ScopedLock cbl (proc.getCallbackLock());
            if (proc.isSuspended())   // prima di toccare il buffer: il segnale passa invariato
                continue;

            for (int c = 2; c < nch; ++c)
                b.clear (c, 0, n);

            if (s->numIns == 1)   // plugin mono: somma L+R in ingresso
            {
                b.addFrom (0, 0, b, 1, 0, n);
                b.applyGain (0, 0, n, 0.5f);
            }

            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), nch, n);

            const auto t0 = juce::Time::getHighResolutionTicks();
            bool failed = false;
            PluginGuard::callProcess (&proc, &view, &midi, &failed);
            if (failed)
            {
                // il plugin si e' bloccato: lo si esclude e si toglie l'audio eventualmente sporco
                s->crashed = true;
                for (int c = 0; c < nch; ++c) b.clear (c, 0, n);
                midi.clear();
                continue;
            }
            const float load = (float) (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / blockSeconds);
            s->cpuLoad = s->cpuLoad.load() + cpuAlpha * (load - s->cpuLoad.load());
            atomicMax (s->cpuPeak, load);

            // NaN/infinito: un plugin instabile renderebbe muta (o assordante) tutta la catena
            if (! allFinite (b, nch, n))
            {
                for (int c = 0; c < nch; ++c) b.clear (c, 0, n);
                s->nonFiniteCount.fetch_add (1, std::memory_order_relaxed);
            }

            if (s->numOuts == 1)
                b.copyFrom (1, 0, b, 0, 0, n);
            if (diagMid && ! firstDone) { firstDone = true; diag.write (1, b, n); }   // uscita del primo effetto attivo
        }
    }

    /** true se nessun campione e' NaN o infinito (esponente tutto a 1). Solo operazioni intere: veloce,
        vettorizzabile e non eliminabile dalle opzioni di virgola mobile veloce del compilatore. */
    static bool allFinite (const juce::AudioBuffer<float>& b, int numCh, int n) noexcept
    {
        juce::uint32 bad = 0;
        for (int c = 0; c < numCh; ++c)
        {
            const float* x = b.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                juce::uint32 u;
                std::memcpy (&u, x + i, sizeof (u));
                bad |= (u & 0x7f800000u) == 0x7f800000u ? 1u : 0u;
            }
        }
        return bad == 0;
    }

    static float finiteOrZero (float v) noexcept { return std::isfinite (v) ? v : 0.0f; }

    static void applyFader (Track& t, int n, bool audible)
    {
        auto& b = t.buffer;
        const float db = t.gainDb.load();
        const float g = (! audible || db <= -60.0f) ? 0.0f : juce::Decibels::decibelsToGain (db);
        const float p = t.pan.load();
        const float gL = g * (p > 0.0f ? 1.0f - p : 1.0f);
        const float gR = g * (p < 0.0f ? 1.0f + p : 1.0f);

        b.applyGainRamp (0, 0, n, t.lastGainL, gL);
        b.applyGainRamp (1, 0, n, t.lastGainR, gR);
        t.lastGainL = gL;
        t.lastGainR = gR;

        if (! uiWatching.load (std::memory_order_relaxed)) return;   // solo misure da qui in poi: il suono e' gia' fatto
        // i meter ricevono solo valori finiti (un NaN resterebbe nel picco e nell'energia)
        const float mL = finiteOrZero (b.getMagnitude (0, 0, n));
        const float mR = finiteOrZero (b.getMagnitude (1, 0, n));
        atomicMax (t.peakL, mL);
        atomicMax (t.peakR, mR);
        const float rL = finiteOrZero (b.getRMSLevel (0, 0, n)), rR = finiteOrZero (b.getRMSLevel (1, 0, n));
        // fetch_add: l'interfaccia azzera con exchange nello stesso momento senza perdere blocchi
        t.energyL.fetch_add (rL * rL * (float) n, std::memory_order_relaxed);
        t.energyR.fetch_add (rR * rR * (float) n, std::memory_order_relaxed);
        t.energySamples.fetch_add (n, std::memory_order_relaxed);
        if (t.uid == analysisTap.uid.load (std::memory_order_relaxed)) analysisTap.push (b, n);
    }
public:
    static inline AnalysisTap analysisTap;   // analizzatore dell'interfaccia
    static inline std::atomic<bool> uiWatching { true };   // la finestra principale si vede: servono livelli e campioni
    static inline DiagRecorder diag;         // registrazione di diagnosi (menu della traccia)
private:

    void prepareTrack (Track& t) const
    {
        t.midi.ensureSize (2048);
        t.buffer.setSize (maxChannels, juce::jmax (4096, blockSize * 2), false, true, false);
        t.buffer.clear();
        t.fadeBuffer.setSize (maxChannels, juce::jmax (4096, blockSize * 2), false, true, false);
        t.fadeBuffer.clear();
    }

    static void releasePlugins (Track& t)
    {
        t.fadeLeft = 0;   // una sfumata in corso si chiude: la catena vecchia la libera collectFinishedFades
        for (auto& p : t.fadingPlugins) p->release();
        for (auto& p : t.plugins)       p->release();
    }

    static void configureBuses (juce::AudioPluginInstance& p)
    {
        auto layout = p.getBusesLayout();
        if (layout.inputBuses.size() == 0 && layout.outputBuses.size() == 0)
            return;

        auto tryLayout = [&p] (juce::AudioProcessor::BusesLayout l)
        {
            return p.checkBusesLayoutSupported (l) && p.setBusesLayout (l);
        };

        const bool inOk  = layout.inputBuses.size() == 0  || layout.getMainInputChannelSet()  == juce::AudioChannelSet::stereo();
        const bool outOk = layout.outputBuses.size() == 0 || layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
        if (inOk && outOk)
            return;   // già stereo: non toccare (alcuni plugin vanno in silenzio se si disattiva il sidechain)

        // porta solo il bus principale a stereo, lasciando invariati gli altri (sidechain)
        auto stereo = layout;
        if (stereo.inputBuses.size() > 0)  stereo.inputBuses.getReference (0)  = juce::AudioChannelSet::stereo();
        if (stereo.outputBuses.size() > 0) stereo.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
        tryLayout (stereo);
    }

    static void updateChannelInfo (PluginSlot& s, juce::AudioPluginInstance& p)
    {
        s.numIns  = p.getTotalNumInputChannels();
        s.numOuts = p.getTotalNumOutputChannels();
        s.numChannels = juce::jmax (s.numIns, s.numOuts);
        // non acceptsMidi(): molti effetti VST3 hanno un ingresso eventi ma senza audio in ingresso tacciono
        // (devono poter andare in pausa). Strumenti, plugin senza ingresso audio e generatori MIDI restano svegli.
        s.soundsWithoutInput = s.description.isInstrument || s.numIns == 0 || p.producesMidi();
    }

    /** Message thread (o sotto il lock): rate/blocco + prepareToPlay protetto, poi canali aggiornati.
        Un plugin gia' in crash non si tocca; uno che va in crash qui viene escluso. */
    void preparePlugin (PluginSlot& s) const
    {
        if (s.instance == nullptr || s.crashed.load()) return;
        s.instance->setRateAndBufferSizeDetails (sampleRate, blockSize);
        bool failed = false;
        PluginGuard::callPrepare (s.instance.get(), sampleRate, blockSize, &failed);
        if (failed) s.crashed = true;
        else        updateChannelInfo (s, *s.instance);
    }

    static juce::XmlElement* trackToXml (const Track& t, const juce::String& tag)
    {
        auto* e = new juce::XmlElement (tag);
        e->setAttribute ("name", t.name);
        e->setAttribute ("colour", t.colour.toString());
        e->setAttribute ("inDev", t.inRoute.device);
        e->setAttribute ("input", t.inRoute.channel);
        e->setAttribute ("stereo", t.inRoute.stereo);
        e->setAttribute ("outDev", t.outRoute.device);
        e->setAttribute ("outCh", t.outRoute.channel);
        e->setAttribute ("outStereo", t.outRoute.stereo);
        e->setAttribute ("mono", t.monoToStereo.load());
        e->setAttribute ("gain", (double) t.gainDb.load());
        e->setAttribute ("pan", (double) t.pan.load());
        e->setAttribute ("mute", t.mute.load());
        e->setAttribute ("solo", t.solo.load());

        if (t.activePreset.isNotEmpty())
            e->setAttribute ("preset", t.activePreset);

        for (auto& p : t.plugins)
        {
            auto* s = e->createNewChildElement ("SLOT");
            s->setAttribute ("bypass", p->bypassed.load());
            s->addChildElement (p->description.createXml().release());

            if (p->instance != nullptr)
            {
                juce::MemoryBlock mb;
                p->getState (mb);
                s->setAttribute ("state", mb.toBase64Encoding());
            }
        }
        return e;
    }

    void applyTrackXml (Track& t, const juce::XmlElement& e, const DescriptionResolver& resolve, juce::StringArray& errors)
    {
        t.name = e.getStringAttribute ("name", t.name);
        if (e.hasAttribute ("colour"))   // salvato da trackToXml; senza, resta il colore predefinito
            t.colour = juce::Colour::fromString (e.getStringAttribute ("colour"));
        t.inRoute  = { e.getStringAttribute ("inDev"), e.getIntAttribute ("input", -1), e.getBoolAttribute ("stereo", false) };
        t.outRoute = { e.getStringAttribute ("outDev", t.isMaster ? "" : "@master"), e.getIntAttribute ("outCh", 0), e.getBoolAttribute ("outStereo", true) };
        t.monoToStereo = e.getBoolAttribute ("mono", false);
        // valori dal file limitati al range dei controlli (fader -60..+12 dB, pan -1..1)
        const auto gain = (float) e.getDoubleAttribute ("gain", 0.0);
        const auto pan  = (float) e.getDoubleAttribute ("pan", 0.0);
        t.gainDb = std::isfinite (gain) ? juce::jlimit (-60.0f, 12.0f, gain) : 0.0f;
        t.pan    = std::isfinite (pan)  ? juce::jlimit (-1.0f, 1.0f, pan)    : 0.0f;
        t.mute   = e.getBoolAttribute ("mute", false);
        t.solo   = e.getBoolAttribute ("solo", false);

        t.legacyPresets.clear();
        t.presetIncomplete = false;
        t.activePreset = e.getStringAttribute ("preset");
        if (auto* ps = e.getChildByName ("PRESETS"))   // formato vecchio: preset dentro il progetto
        {
            for (auto* pe : ps->getChildWithTagNameIterator ("PRESET"))
                if (auto* c = pe->getChildByName ("BMLIVE_FXCHAIN"))
                    t.legacyPresets.push_back ({ pe->getStringAttribute ("name", "Preset"), std::make_unique<juce::XmlElement> (*c) });
            const int a = ps->getIntAttribute ("active", -1);
            if (t.activePreset.isEmpty() && a >= 0 && a < (int) t.legacyPresets.size())
                t.activePreset = t.legacyPresets[(size_t) a].name;
        }

        for (auto* s : e.getChildWithTagNameIterator ("SLOT"))
        {
            auto* d = s->getChildByName ("PLUGIN");
            if (d == nullptr) continue;

            juce::PluginDescription desc;
            if (! desc.loadFromXml (*d)) continue;
            desc = resolve (desc);

            juce::MemoryBlock state;
            state.fromBase64Encoding (s->getStringAttribute ("state"));

            if (deferTo != nullptr)
            {
                deferTo->push_back ({ t.uid, desc, std::move (state), s->getBoolAttribute ("bypass", false) });
                t.loading = true;   // resta in silenzio finche' la catena non e' completa (niente audio senza effetti)
                continue;
            }
            juce::String err;
            if (addPlugin (t, desc, err, &state, s->getBoolAttribute ("bypass", false)) == nullptr)
                errors.add (t.name + ": " + desc.name + " (" + err + ")");
        }
    }

    //==============================================================================
    juce::AudioPluginFormatManager& formatManager;
    std::vector<PendingPlugin>* deferTo = nullptr;
    juce::CriticalSection lock;
    std::vector<std::unique_ptr<Track>> tracks;
    std::unique_ptr<Track> master;
    std::vector<AuxDevice*> auxDevices;
    int testPosition = 0;

    double sampleRate = 48000.0;
    int blockSize = 512;
    std::array<int, maxDeviceChannels> inMap {}, outMap {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
