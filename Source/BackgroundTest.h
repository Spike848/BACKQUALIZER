#pragma once
#include "MainComponent.h"

// WinUtil.cpp
void   bqUsageBegin();
struct BqUsage { double process = 0.0, thread = 0.0, gpu = 0.0; };
BqUsage bqUsageEnd();
unsigned long long bqThreadCycles();
double bqCyclesToPercent (unsigned long long cycles);   // della finestra di misura appena chiusa, in % di UN core
void   bqTestShow (void* hwnd, int mode);               // 0 = davanti a tutte senza attivarla, 1 = ridotta a icona, 2 = ripristinata senza attivarla
void   bqTestNoActivate (void* hwnd);
void*  bqTestCover (int x, int y, int w, int h);        // finestra opaca vuota davanti a tutto (pixel fisici)
void   bqTestUncover (void* hwnd);
void   bqTestPhysicalBounds (void* hwnd, int& x, int& y, int& w, int& h);
unsigned int bqUserIdleMs();

/** Quanto pesa il programma nei vari stati della finestra: in primo piano, visibile ma non attiva, coperta, ridotta a icona, nella tray,
    con 0, 1 e 3 finestre di effetti aperte. Segnale finto, niente scheda audio ne' impostazioni vere.
    Uso: BACKQUALIZER.exe --test-background "risultato.txt" [solo gli stati che contengono questo testo]
    Le finestre non prendono mai il fuoco; se qualcuno tocca mouse o tastiera la prova si ferma e si chiude da sola. */
struct BackgroundTest : private juce::Timer
{
    enum State { active, activeSilent, inactive, covered, minimised, tray };
    struct Step { State state; int fx; };

    /** Sopra a tutto il contenuto: conta i ridisegni e la loro area. */
    struct Probe : juce::Component
    {
        Probe() { setInterceptsMouseClicks (false, false); setAlwaysOnTop (true); }
        void paint (juce::Graphics& g) override { ++count; const auto c = g.getClipBounds(); area += (double) c.getWidth() * c.getHeight() / juce::jmax (1.0, (double) getWidth() * getHeight()); }
        static inline int count = 0;
        static inline double area = 0.0;
    };

    BackgroundTest (juce::DocumentWindow& w, MainComponent& m, const juce::File& f, const juce::String& filterIn, std::function<void()> doneIn)
        : win (w), mc (m), out (f), filter (filterIn), done (std::move (doneIn))
    {
        for (int fx : { 0, 1, 3 })
            for (auto s : { active, activeSilent, covered, inactive, minimised, tray })   // dopo la coperta una visibile: si misura anche la ripresa
                if (filter.isEmpty() || name ({ s, fx }).contains (filter)) steps.push_back ({ s, fx });
        log << juce::String ("stato").paddedRight (' ', 40) << "  CPU tot   messaggi  prova     GPU 3D    disegni/s  finestre intere/s\n";
        addProbe (win);
        startMs = juce::Time::getMillisecondCounter();
        feeder = std::thread ([this] { feed(); });
        startTimer (1500);
    }
    ~BackgroundTest() override { shut(); }

    static juce::String name (Step s)
    {
        static const char* n[] = { "attiva, con audio", "attiva, in silenzio", "visibile non attiva", "coperta", "ridotta a icona", "nella tray" };
        return juce::String (s.fx) + " effetti, " + n[(int) s.state];
    }

private:
    void addProbe (juce::DocumentWindow& w)
    {
        auto* p = probes.add (new Probe());
        auto* c = w.getContentComponent();
        c->addAndMakeVisible (p);
        p->setBounds (c->getLocalBounds());
    }
    void setFx (int n)
    {
        if (n == (int) fxWins.size()) return;
        const juce::ScopedLock sl (fxLock);
        while ((int) fxWins.size() > n) { probes.removeLast(); fxWins.pop_back(); slots.pop_back(); }
        using K = AuditionFx::Kind;
        static const K kinds[] = { K::multiband, K::compressor, K::pitchCorrector };
        while ((int) fxWins.size() < n)
        {
            const auto d = builtinFxDescription (kinds[fxWins.size()]);
            auto s = std::make_unique<PluginSlot>();
            s->instance = AuditionFx::create (d);
            s->description = d;
            s->instance->setRateAndBufferSizeDetails (48000.0, 480);
            s->instance->prepareToPlay (48000.0, 480);
            fxWins.push_back (std::make_unique<PluginWindow> (*s, "prova", [] (PluginWindow*) {}));
            slots.push_back (std::move (s));
            auto& w = *fxWins.back();
            w.setTopLeftPosition (60 + 60 * (int) fxWins.size(), 80 + 60 * (int) fxWins.size());
            bqTestNoActivate (w.getWindowHandle());
            addProbe (w);
        }
    }
    void apply (Step s)
    {
        const bool grew = s.fx > (int) fxWins.size();
        if (cover != nullptr) { bqTestUncover (cover); cover = nullptr; uncoveredAt = juce::Time::getMillisecondCounterHiRes(); }
        std::vector<juce::DocumentWindow*> all { &win };
        silent = s.state == activeSilent;
        if (s.state != tray && ! win.isVisible()) win.setVisible (true);
        setFx (s.fx);
        for (auto& w : fxWins) all.push_back (w.get());
        if (wasMinimised && s.state != minimised) { for (auto* w : all) bqTestShow (w->getWindowHandle(), 2); wasMinimised = false; }
        if (s.state == minimised) { for (auto* w : all) bqTestShow (w->getWindowHandle(), 1); wasMinimised = true; }
        else if (s.state == tray) win.setVisible (false);
        else for (auto* w : all) bqTestShow (w->getWindowHandle(), 0);
        if (s.state == tray) for (size_t i = 1; i < all.size(); ++i) bqTestShow (all[i]->getWindowHandle(), 0);
        onState (s.state == active || s.state == activeSilent ? all.back()->getWindowHandle() : nullptr);
        if (s.state == covered)
        {
            juce::Rectangle<int> r;
            for (auto* w : all) { int x, y, ww, h; bqTestPhysicalBounds (w->getWindowHandle(), x, y, ww, h); r = r.isEmpty() ? juce::Rectangle<int> (x, y, ww, h) : r.getUnion ({ x, y, ww, h }); }
            r = r.expanded (30);
            cover = bqTestCover (r.getX(), r.getY(), r.getWidth(), r.getHeight());
        }
        // apertura animata degli effetti (1,7 s), discesa dei meter e controllo delle finestre coperte: fuori dalla misura
        startTimer (s.state == activeSilent ? 12000 : grew ? 2600 : 1300);
    }
    void timerCallback() override
    {
        stopTimer();
        // BQ_ALTRO_DESKTOP=1: lanciata su un desktop separato, che nessuno vede (non da' fastidio a chi lavora)
        static const bool apart = juce::SystemStats::getEnvironmentVariable ("BQ_ALTRO_DESKTOP", {}) == "1";
        if (! apart && bqUserIdleMs() + 300 < juce::Time::getMillisecondCounter() - startMs) { log << "interrotta: qualcuno sta usando il computer\n"; finish(); return; }
        if (measuring)
        {
            const auto u = bqUsageEnd();
            const double feed = bqCyclesToPercent (feederCycles.load() - feed0), secs = (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;
            auto pc = [] (double v) { return (juce::String (v, 2) + "%").paddedRight (' ', 10); };
            log << name (steps[(size_t) index]).paddedRight (' ', 40) << "  " << pc (u.process - feed) << pc (u.thread) << pc (feed) << pc (u.gpu)
                << juce::String (Probe::count / secs, 1).paddedRight (' ', 11) << juce::String (Probe::area / secs, 2) << "\n";
            measuring = false;
            ++index;
        }
        else if (index >= 0)
        {
            measuring = true;
            Probe::count = 0; Probe::area = 0.0;
            t0 = juce::Time::getMillisecondCounterHiRes();
            feed0 = feederCycles.load();
            bqUsageBegin();
            startTimer (2500);
            return;
        }
        else index = 0;
        if (index >= (int) steps.size()) { finish(); return; }
        apply (steps[(size_t) index]);
    }
    void finish()
    {
        out.replaceWithText (log);
        shut();
        if (done) juce::MessageManager::callAsync (done);
    }
    void shut()
    {
        stop = true;
        if (feeder.joinable()) feeder.join();
        if (cover != nullptr) { bqTestUncover (cover); cover = nullptr; }
        probes.clear();
        fxWins.clear();
        slots.clear();
    }
    /** Fa la parte della scheda audio: livelli delle tracce, campioni per l'analizzatore, blocchi negli effetti aperti. */
    void feed()
    {
        juce::ScopedNoDenormals noDenormals;   // come nel motore
        juce::AudioBuffer<float> voice (2, 48000), b (2, 480);
        double ph = 0.0;
        juce::Random rnd (5);
        for (int i = 0; i < 48000; ++i)
        {
            const double t = i / 48000.0, env = std::pow (0.5 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 2.0 * t), 2.0);
            double v = 0.0;
            ph += juce::MathConstants<double>::twoPi * 180.0 / 48000.0;
            for (int h = 1; h <= 24; ++h) v += std::sin (ph * h) / h;
            const float n = (rnd.nextFloat() - 0.5f) * 0.02f;
            voice.setSample (0, i, (float) (0.3 * env * v) + n); voice.setSample (1, i, (float) (0.25 * env * v) - n);
        }
        juce::MidiBuffer m;
        int at = 0;
        auto raise = [] (std::atomic<float>& a, float v) { if (v > a.load()) a = v; };
        while (! stop)
        {
            auto block = [&] { if (silent) b.clear(); else for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, voice, c, at, 480); };
            block();
            auto level = [&] (Track& t, float g)
            {
                raise (t.peakL, b.getMagnitude (0, 0, 480) * g); raise (t.peakR, b.getMagnitude (1, 0, 480) * g);
                const float l = b.getRMSLevel (0, 0, 480) * g, r = b.getRMSLevel (1, 0, 480) * g;
                t.energyL.fetch_add (l * l * 480.0f); t.energyR.fetch_add (r * r * 480.0f); t.energySamples.fetch_add (480);
                if (t.uid == AudioEngine::analysisTap.uid.load()) AudioEngine::analysisTap.push (b, 480);
            };
            float g = 1.0f;
            for (auto& t : mc.getEngine().getTracks()) { level (*t, g); g *= 0.8f; }
            level (mc.getEngine().getMaster(), 1.0f);
            if (const juce::ScopedTryLock sl (fxLock); sl.isLocked())
                for (auto& s : slots) { block(); s->instance->processBlock (b, m); }
            at = (at + 480) % 48000;
            feederCycles = bqThreadCycles();
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
    }

public:
    std::function<void (void*)> onState = [] (void*) {};   // finestra da considerare attiva (nullptr = nessuna)
private:
    juce::DocumentWindow& win;
    MainComponent& mc;
    juce::File out;
    juce::String filter, log;
    std::function<void()> done;
    std::vector<Step> steps;
    int index = -1;
    bool measuring = false, wasMinimised = false;
    double t0 = 0.0;
    juce::uint32 startMs = 0;
    unsigned long long feed0 = 0;
    std::atomic<unsigned long long> feederCycles { 0 };
    std::atomic<bool> stop { false }, silent { false };
    std::thread feeder;
    void* cover = nullptr;
    juce::CriticalSection fxLock;
    double uncoveredAt = 0.0;
    WindowActivity::Watch seen { win, [this]
    {
        if (uncoveredAt > 0.0 && ! seen.hidden()) { log << "  (torna a vedersi: ripartita dopo " << juce::String (juce::Time::getMillisecondCounterHiRes() - uncoveredAt, 0) << " ms)\n"; uncoveredAt = 0.0; }
    } };
    std::vector<std::unique_ptr<PluginSlot>> slots;
    std::vector<std::unique_ptr<PluginWindow>> fxWins;
    juce::OwnedArray<Probe> probes;
};
