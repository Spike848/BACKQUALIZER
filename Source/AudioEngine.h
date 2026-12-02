#pragma once

#include <JuceHeader.h>
#include "AuditionEffects.h"

//==============================================================================
/** Un plugin (VST/VST3) inserito in una catena effetti. */
struct PluginSlot
{
    std::unique_ptr<juce::AudioPluginInstance> instance;
    juce::PluginDescription description;
    std::atomic<bool> bypassed { false };
    int numIns = 2, numOuts = 2, numChannels = 2;
};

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
/** Dispositivo audio aggiuntivo (es. cavo virtuale) collegato al motore tramite un buffer FIFO. */
class AuxDevice : public juce::AudioIODeviceCallback
{
public:
    AuxDevice (const juce::String& deviceName, bool input)
        : name (deviceName), isInput (input)
    {
        fifoBuffer.setSize (2, fifoSize);
        scratch.setSize (2, 8192);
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

        // latenza minima: parte con il buffer più grande + un margine e cresce solo se servono (niente click)
        minTarget = juce::jmax (blockSize, device->getCurrentBufferSizeSamples()) + 32;
        maxTarget = juce::jmax (blockSize, device->getCurrentBufferSizeSamples()) * 4;
        target = minTarget;
        fifo.reset();
        primedConsumer = false;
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

    bool isOpen() const noexcept { return device != nullptr; }

    // ---- lato motore (thread audio principale) ----
    void pushFromMain (int n)   // uscita: manda scratch al dispositivo
    {
        if (fifo.getNumReady() > target * 4)   // il dispositivo consuma più lentamente: salta un blocco
            return;
        write (scratch.getReadPointer (0), scratch.getReadPointer (1), n);
    }

    void pullToMain (int n)     // ingresso: riempie scratch dal dispositivo
    {
        scratch.clear (0, n);
        if (! primedConsumer)
        {
            if (fifo.getNumReady() < target) return;
            primedConsumer = true;
        }
        if (fifo.getNumReady() > target * 4)   // troppo audio accumulato: scarta l'eccesso
            fifo.finishedRead (fifo.getNumReady() - target);
        if (read (scratch.getWritePointer (0), scratch.getWritePointer (1), n) < n)
            underrun();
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

        if (! primedConsumer)
        {
            if (fifo.getNumReady() < target) return;
            primedConsumer = true;
        }

        float* l = numOut > 0 ? out[0] : nullptr;
        float* r = numOut > 1 ? out[1] : nullptr;
        if (l == nullptr) return;
        if (r != nullptr)
        {
            if (read (l, r, n) < n) underrun();
        }
        else
        {
            tmp.setSize (1, n, false, false, true);
            if (read (l, tmp.getWritePointer (0), n) < n) underrun();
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
        int s1, n1, s2, n2;
        fifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) { fifoBuffer.copyFrom (0, s1, l, n1); fifoBuffer.copyFrom (1, s1, r, n1); }
        if (n2 > 0) { fifoBuffer.copyFrom (0, s2, l + n1, n2); fifoBuffer.copyFrom (1, s2, r + n1, n2); }
        fifo.finishedWrite (n1 + n2);
    }

    int read (float* l, float* r, int n)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (juce::jmin (n, fifo.getNumReady()), s1, n1, s2, n2);
        if (n1 > 0) { juce::FloatVectorOperations::copy (l, fifoBuffer.getReadPointer (0, s1), n1); juce::FloatVectorOperations::copy (r, fifoBuffer.getReadPointer (1, s1), n1); }
        if (n2 > 0) { juce::FloatVectorOperations::copy (l + n1, fifoBuffer.getReadPointer (0, s2), n2); juce::FloatVectorOperations::copy (r + n1, fifoBuffer.getReadPointer (1, s2), n2); }
        fifo.finishedRead (n1 + n2);
        return n1 + n2;
    }

    static constexpr int fifoSize = 32768;
    juce::AbstractFifo fifo { fifoSize };
    juce::AudioBuffer<float> fifoBuffer, tmp;
    std::unique_ptr<juce::AudioIODevice> device;
    int target = 1024, minTarget = 256, maxTarget = 4096;
    void underrun() { primedConsumer = false; target = juce::jmin (maxTarget, target + 64); }
    bool primedConsumer = false;   // toccato solo dal thread che consuma

    JUCE_DECLARE_NON_COPYABLE (AuxDevice)
};

//==============================================================================
/** Una traccia: ingresso live -> catena VST -> fader/pan -> master. */
struct Track
{
    explicit Track (bool master = false) : isMaster (master) {}

    const bool isMaster;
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
    std::atomic<bool>  solo         { false };

    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };

    // modificato solo dal message thread sotto il lock dell'engine
    std::vector<std::unique_ptr<PluginSlot>> plugins;

    // stato usato solo dal thread audio
    juce::AudioBuffer<float> buffer;
    float lastGainL = 0.0f, lastGainR = 0.0f;
};

//==============================================================================
class AudioEngine : public juce::AudioIODeviceCallback
{
public:
    static constexpr int maxChannels = 16;
    static constexpr int maxDeviceChannels = 64;

    explicit AudioEngine (juce::AudioPluginFormatManager& fm) : formatManager (fm)
    {
        master = std::make_unique<Track> (true);
        master->name = "Master";
        master->outRoute = { "", 0, true };
        master->outKind = Track::OutMain;
        prepareTrack (*master);
        midi.ensureSize (2048);
        inMap.fill (-1);
        outMap.fill (-1);
    }

    ~AudioEngine() override
    {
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
        std::vector<std::unique_ptr<PluginSlot>> deadMaster;
        {
            const juce::ScopedLock sl (lock);
            dead = std::move (tracks);
            tracks.clear();
            deadMaster = std::move (master->plugins);
            master->plugins.clear();
        }
        for (auto& t : dead) releasePlugins (*t);
        for (auto& p : deadMaster) if (p->instance) p->instance->releaseResources();

        master->gainDb = 0.0f;
        master->pan = 0.0f;
        master->mute = false;
    }

    //==============================================================================
    PluginSlot* addPlugin (Track& track, const juce::PluginDescription& desc, juce::String& error,
                           const juce::MemoryBlock* state = nullptr, bool bypassed = false, int insertIndex = -1)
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
        instance->prepareToPlay (sampleRate, blockSize);

        if (state != nullptr && state->getSize() > 0)
            instance->setStateInformation (state->getData(), (int) state->getSize());

        auto slot = std::make_unique<PluginSlot>();
        slot->description = desc;
        slot->bypassed = bypassed;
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
        if (dead != nullptr && dead->instance != nullptr)
            dead->instance->releaseResources();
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
        blockSize  = juce::jmax (16, device->getCurrentBufferSizeSamples());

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
            for (auto& p : t.plugins)
            {
                if (p->instance == nullptr) continue;
                p->instance->releaseResources();
                p->instance->setRateAndBufferSizeDetails (sampleRate, blockSize);
                p->instance->prepareToPlay (sampleRate, blockSize);
            }
        };

        for (auto& t : tracks) prepareAll (*t);
        prepareAll (*master);
    }

    void audioDeviceStopped() override {}

    /** Solo per l'autotest: prepara l'engine senza un dispositivo reale. */
    void prepareForTest (double sr, int bs, int numIn, int numOut)
    {
        const juce::ScopedLock sl (lock);
        sampleRate = sr;
        blockSize = bs;
        for (int c = 0; c < maxDeviceChannels; ++c)
        {
            inMap[(size_t) c]  = c < numIn  ? c : -1;
            outMap[(size_t) c] = c < numOut ? c : -1;
        }
        for (auto& t : tracks) prepareTrack (*t);
        prepareTrack (*master);
    }

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn,
                                           float* const* out, int numOut,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        juce::ScopedNoDenormals noDenormals;

        for (int i = 0; i < numOut; ++i)
            if (out[i] != nullptr)
                juce::FloatVectorOperations::clear (out[i], numSamples);

        const juce::ScopedLock sl (lock);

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

    /** Ricarica uno stato. Restituisce la lista di errori (plugin non trovati, ecc.). */
    juce::StringArray loadState (const juce::XmlElement& root, const DescriptionResolver& resolve,
                                 const std::function<juce::Colour (int)>& defaultColour)
    {
        juce::StringArray errors;
        clearAll();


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
    void processChunk (const float* const* in, int numIn, float* const* out, int numOut, int n)
    {
        auto& mb = master->buffer;
        if (n > mb.getNumSamples() || n > 8192)
            return;

        mb.clear (0, n);

        for (auto* a : auxDevices)
        {
            if (a->isInput) a->pullToMain (n);
            else            a->scratch.clear (0, n);
        }

        bool anySolo = false;
        for (auto& t : tracks)
            anySolo = anySolo || t->solo.load();

        for (auto& tp : tracks)
        {
            auto& t = *tp;
            auto& b = t.buffer;
            if (n > b.getNumSamples())
                continue;

            b.clear (0, n);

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
            }

            processPlugins (t, n);

            // MONO anche dopo i plugin: L e R escono identici, campione per campione
            if (t.monoToStereo.load())
            {
                b.addFrom (0, 0, b, 1, 0, n);
                b.applyGain (0, 0, n, 0.5f);
                b.copyFrom (1, 0, b, 0, 0, n);
            }

            const bool audible = ! t.mute.load() && (! anySolo || t.solo.load());
            applyFader (t, n, audible);

            routeOutput (t, b, out, numOut, n);
        }

        processPlugins (*master, n);
        applyFader (*master, n, ! master->mute.load());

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
            testSamplesRemaining = juce::jmax (0, remaining - n);
            if (testSamplesRemaining.load() == 0) testPosition = 0;
        }

        {
            auto* l = mb.getReadPointer (0);
            auto* r = mb.getReadPointer (1);
            float d = 0.0f, p = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                d = juce::jmax (d, std::abs (l[i] - r[i]));
                p = juce::jmax (p, std::abs (l[i]), std::abs (r[i]));
            }
            if (d > lrMaxDiff.load()) lrMaxDiff = d;
            if (p > lrPeak.load())    lrPeak = p;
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

    void processPlugins (Track& t, int n)
    {
        auto& b = t.buffer;

        for (auto& s : t.plugins)
        {
            if (s->bypassed.load() || s->instance == nullptr)
                continue;

            const int nch = s->numChannels;
            if (nch <= 0 || nch > b.getNumChannels())
                continue;

            for (int c = 2; c < nch; ++c)
                b.clear (c, 0, n);

            if (s->numIns == 1)   // plugin mono: somma L+R in ingresso
            {
                b.addFrom (0, 0, b, 1, 0, n);
                b.applyGain (0, 0, n, 0.5f);
            }

            juce::AudioBuffer<float> view (b.getArrayOfWritePointers(), nch, n);
            midi.clear();

            auto& proc = *s->instance;
            const juce::ScopedLock cbl (proc.getCallbackLock());
            if (proc.isSuspended())
                continue;

            proc.processBlock (view, midi);

            if (s->numOuts == 1)
                b.copyFrom (1, 0, b, 0, 0, n);
        }
    }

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

        const float mL = b.getMagnitude (0, 0, n);
        const float mR = b.getMagnitude (1, 0, n);
        if (mL > t.peakL.load()) t.peakL = mL;
        if (mR > t.peakR.load()) t.peakR = mR;
    }

    void prepareTrack (Track& t) const
    {
        t.buffer.setSize (maxChannels, juce::jmax (4096, blockSize * 2), false, true, false);
        t.buffer.clear();
    }

    static void releasePlugins (Track& t)
    {
        for (auto& p : t.plugins)
            if (p->instance != nullptr)
                p->instance->releaseResources();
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

        for (auto& p : t.plugins)
        {
            auto* s = e->createNewChildElement ("SLOT");
            s->setAttribute ("bypass", p->bypassed.load());
            s->addChildElement (p->description.createXml().release());

            if (p->instance != nullptr)
            {
                juce::MemoryBlock mb;
                p->instance->getStateInformation (mb);
                s->setAttribute ("state", mb.toBase64Encoding());
            }
        }
        return e;
    }

    void applyTrackXml (Track& t, const juce::XmlElement& e, const DescriptionResolver& resolve, juce::StringArray& errors)
    {
        t.name = e.getStringAttribute ("name", t.name);
        t.inRoute  = { e.getStringAttribute ("inDev"), e.getIntAttribute ("input", -1), e.getBoolAttribute ("stereo", false) };
        t.outRoute = { e.getStringAttribute ("outDev", t.isMaster ? "" : "@master"), e.getIntAttribute ("outCh", 0), e.getBoolAttribute ("outStereo", true) };
        t.monoToStereo = e.getBoolAttribute ("mono", false);
        t.gainDb = (float) e.getDoubleAttribute ("gain", 0.0);
        t.pan    = (float) e.getDoubleAttribute ("pan", 0.0);
        t.mute   = e.getBoolAttribute ("mute", false);
        t.solo   = e.getBoolAttribute ("solo", false);

        for (auto* s : e.getChildWithTagNameIterator ("SLOT"))
        {
            auto* d = s->getChildByName ("PLUGIN");
            if (d == nullptr) continue;

            juce::PluginDescription desc;
            if (! desc.loadFromXml (*d)) continue;
            desc = resolve (desc);

            juce::MemoryBlock state;
            state.fromBase64Encoding (s->getStringAttribute ("state"));

            juce::String err;
            if (addPlugin (t, desc, err, &state, s->getBoolAttribute ("bypass", false)) == nullptr)
                errors.add (t.name + ": " + desc.name + " (" + err + ")");
        }
    }

    //==============================================================================
    juce::AudioPluginFormatManager& formatManager;
    juce::CriticalSection lock;
    std::vector<std::unique_ptr<Track>> tracks;
    std::unique_ptr<Track> master;
    juce::MidiBuffer midi;
    std::vector<AuxDevice*> auxDevices;
    int testPosition = 0;

    double sampleRate = 48000.0;
    int blockSize = 512;
    std::array<int, maxDeviceChannels> inMap {}, outMap {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
};
