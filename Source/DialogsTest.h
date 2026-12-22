#pragma once
#include "MainComponent.h"
#include "ApoImportPanel.h"
#include "AudioSettingsPanel.h"
#include "UiSelfTest.h"

/** Foto di tutte le finestre secondarie (impostazioni audio, plugin, preset, messaggi, menu, suggerimenti).
    Uso: BACKQUALIZER.exe --test-dialogs "cartella"
    Modalita' anteprima: impostazioni separate, scheda audio finta, elenco plugin finto, file finti in una cartella temporanea. */
struct DialogsTest
{
    //============================================================================== scheda audio finta
    struct FakeDevice : juce::AudioIODevice
    {
        FakeDevice (const juce::String& n, const juce::String& t) : AudioIODevice (n, t) {}
        static juce::StringArray names (const char* base, int n) { juce::StringArray s; for (int i = 1; i <= n; ++i) s.add (base + juce::String (i)); return s; }
        juce::StringArray getOutputChannelNames() override { return names ("Uscita ", 4); }
        juce::StringArray getInputChannelNames() override  { return names ("Ingresso ", 12); }
        juce::Array<double> getAvailableSampleRates() override { return { 44100.0, 48000.0, 96000.0 }; }
        juce::Array<int> getAvailableBufferSizes() override    { return { 64, 128, 256, 480 }; }
        int getDefaultBufferSize() override { return 128; }
        juce::String open (const juce::BigInteger& i, const juce::BigInteger& o, double r, int b) override
        { ins = i; outs = o; if (r > 0) rate = r; if (b > 0) size = b; opened = true; return {}; }
        void close() override { opened = false; }
        bool isOpen() override { return opened; }
        void start (juce::AudioIODeviceCallback* c) override { cb = c; if (cb != nullptr) cb->audioDeviceAboutToStart (this); }
        void stop() override { if (cb != nullptr) cb->audioDeviceStopped(); cb = nullptr; }
        bool isPlaying() override { return cb != nullptr; }
        juce::String getLastError() override { return {}; }
        int getCurrentBufferSizeSamples() override { return size; }
        double getCurrentSampleRate() override { return rate; }
        int getCurrentBitDepth() override { return 24; }
        juce::BigInteger getActiveOutputChannels() const override { return outs; }
        juce::BigInteger getActiveInputChannels() const override  { return ins; }
        int getOutputLatencyInSamples() override { return 128; }
        int getInputLatencyInSamples() override  { return 128; }
        bool hasControlPanel() const override { return true; }
        juce::BigInteger ins, outs;
        double rate = 48000.0; int size = 128; bool opened = false;
        juce::AudioIODeviceCallback* cb = nullptr;
    };
    struct FakeType : juce::AudioIODeviceType
    {
        explicit FakeType (const juce::String& n) : AudioIODeviceType (n) {}
        void scanForDevices() override {}
        juce::StringArray getDeviceNames (bool in) const override
        { return in ? juce::StringArray { "Microfono (Scheda di prova)", "Linea (Scheda di prova)" } : juce::StringArray { "Altoparlanti (Scheda di prova)", "Cuffie (Scheda di prova)" }; }
        int getDefaultDeviceIndex (bool) const override { return 0; }
        int getIndexOfDevice (juce::AudioIODevice* d, bool) const override { return d != nullptr ? 0 : -1; }
        bool hasSeparateInputsAndOutputs() const override { return true; }
        juce::AudioIODevice* createDevice (const juce::String& o, const juce::String& i) override { return new FakeDevice (o.isNotEmpty() ? o : i, getTypeName()); }
    };

    //==============================================================================
    static void pump (int ms)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (juce::Time::getMillisecondCounter() < end)
            if (! juce::detail::dispatchNextMessageOnSystemQueue (true)) juce::Thread::sleep (2);
    }
    juce::File dir;
    juce::String log;

    void shot (juce::Component& c, const juce::String& name)
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const int n = 10;
        for (int i = 0; i < n; ++i) c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        const auto ms = (juce::Time::getMillisecondCounterHiRes() - t0) / n;
        UiSelfTest::save (c, dir.getChildFile (name + ".png"));
        log << name << ": " << c.getWidth() << "x" << c.getHeight() << ", disegno " << juce::String (ms, 2) << " ms\n";
    }
    /** Menu o messaggio aperto in questo momento (e' il componente modale), poi si chiude senza scegliere. */
    void shotModal (const juce::String& name, int highlight = 0, bool openSub = false)
    {
        auto* m = juce::ModalComponentManager::getInstance()->getModalComponent (0);
        if (m == nullptr) { log << name << ": NON APERTO\n"; return; }
        for (int i = 0; i < highlight; ++i) m->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
        shot (*m, name);
        if (name == "menu_progetto" || name == "msg_errore_breve")
        {
            for (int i = 0; i < 6; ++i) { if (auto* p = m->getPeer()) p->performAnyPendingRepaintsNow(); juce::Thread::sleep (40); }
            if (auto* p = m->getPeer()) captureWindowToPng (p->getNativeHandle(), dir.getChildFile (name + "_schermo.png"), true);
        }
        if (openSub)
        {
            m->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
            if (auto* s = juce::ModalComponentManager::getInstance()->getModalComponent (0); s != m && s != nullptr) shot (*s, name + "_sotto");
        }
        juce::PopupMenu::dismissAllActiveMenus();
        for (int i = 0; i < 4; ++i)
            if (auto* k = juce::ModalComponentManager::getInstance()->getModalComponent (0)) { k->exitModalState (0); pump (20); }
        pump (30);
    }
    void window (juce::TopLevelWindow& w, const juce::String& name, bool frame = true)
    {
        pump (500);
        if (auto* p = w.getPeer()) captureWindowToPng (p->getNativeHandle(), dir.getChildFile (name + "_finestra.png"), frame);
        if (auto* rw = dynamic_cast<juce::ResizableWindow*> (&w)) if (auto* c = rw->getContentComponent()) shot (*c, name);
    }
    template <typename T> static T* find (juce::Component& c)
    {
        for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<T*> (k)) return t; if (auto* t = find<T> (*k)) return t; }
        return nullptr;
    }

    static void run (const juce::File& d) { DialogsTest t; t.dir = d; t.go(); }

    void go()
    {
        using namespace juce;
        dir.createDirectory();
        const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("bq-prova-finestre");
        tmp.deleteRecursively(); tmp.createDirectory();
        MainComponent::previewMode = true;
        auto* mc = new MainComponent();
        ScaledContent sc (mc, 760, 520, ScaledContent::Mode::fill);
        sc.setSize (1500, 860);
        auto& track = *mc->engine.getTracks().front();
        auto& row = *mc->rows.getFirst();

        // impostazioni audio
        {
            AudioDeviceManager dm;
            for (auto* n : { "Windows Audio", "Windows Audio (Low Latency Mode)", "ASIO" }) dm.addAudioDeviceType (std::make_unique<FakeType> (n));
            dm.initialise (4, 2, nullptr, true);
            SimpleWindow w ("Impostazioni audio", new AudioSettingsPanel (dm, mc->engine, nullptr), [] {});
            window (w, "audio");
            if (auto* cb = find<ComboBox> (w)) { cb->showPopup(); shotModal ("audio_tendina", 1); }
            w.setSize (w.getWidth() * 3 / 4, w.getHeight() * 3 / 4);
            window (w, "audio_piccola", false);
            dm.closeAudioDevice();
        }
        // elenco dei plugin
        {
            KnownPluginList list;
            auto add = [&list] (const char* n, const char* f, const char* c, const char* m, const char* v)
            {
                PluginDescription p; p.name = p.descriptiveName = n; p.pluginFormatName = f; p.category = c; p.manufacturerName = m; p.version = v;
                p.fileOrIdentifier = String ("C:\\Prova\\") + n + ".vst3"; p.uniqueId = String (n).hashCode(); list.addType (p);
            };
            for (int i = 1; i <= 22; ++i)
                add (("Compressore " + String (i)).toRawUTF8(), i % 3 ? "VST3" : "VST", i % 2 ? "Fx|Dynamics" : "Fx|EQ", i % 4 ? "Produttore di prova" : "Altro produttore", "1.2.0");
            add ("Riverbero con un nome molto molto lungo per la colonna", "VST3", "Fx|Reverb", "Produttore di prova", "3.0.1");
            list.addToBlacklist ("C:\\Prova\\Plugin difettoso.vst3");
            SimpleWindow w ("Gestione plugin VST / VST3", new PluginManagerPanel (mc->formatManager, list, tmp.getChildFile ("crash.txt"), nullptr), [] {});
            auto* table = find<TableListBox> (w);
            if (table != nullptr) { table->selectRow (2); table->getProperties().set ("bq.hoverRow", 4); }
            for (auto* p : w.getContentComponent()->getChildComponent (0)->getChildren())
                if (auto* fl = dynamic_cast<FileSearchPathListComponent*> (p)) { if (auto* lb = find<ListBox> (*fl)) lb->selectRow (0); break; }
            window (w, "plugin");
            if (auto* pl = find<PluginListComponent> (w))
            {
                pl->createOptionsMenu().showMenuAsync (PopupMenu::Options().withTargetComponent (pl->getOptionsButton())); shotModal ("plugin_opzioni", 3);
                pl->createMenuForRow (1).showMenuAsync (PopupMenu::Options()); shotModal ("plugin_riga", 1);
                pl->scanFor (*mc->formatManager.getFormat (0)); pump (300); shotModal ("plugin_cartelle");
            }
            {
                AlertWindow a (scanTitle(), scanText(), MessageBoxIconType::NoIcon, &w);
                double p = 0.42; a.addButton (TRANS ("Cancel"), 0, KeyPress (KeyPress::escapeKey)); a.addProgressBarComponent (p);
                a.setMessage (TRANS ("Testing") + ":\n\nC:\\Program Files\\Common Files\\VST3\\Produttore di prova\\Compressore 12.vst3");
                a.enterModalState (true); pump (400);
                shotModal ("plugin_scansione");
            }
            w.setSize (w.getWidth() * 2 / 3, w.getHeight() * 2 / 3);
            window (w, "plugin_piccola", false);
        }
        // importa da Equalizer APO
        {
            const auto sets = tmp.getChildFile ("set"); sets.createDirectory();
            for (auto* n : { "Bassi morbidi.txt", "Cuffie da studio.txt", "Palco esterno.txt", "Sala piccola.txt", "Voce chiara.txt" })
                sets.getChildFile (n).replaceWithText ("Preamp: -4 dB\nFilter 1: ON PK Fc 120 Hz Gain 3 dB Q 0.9\nFilter 2: ON PK Fc 2500 Hz Gain -3.5 dB Q 1.4\nFilter 3: ON HS Fc 8000 Hz Gain 4 dB\n");
            PropertiesFile props (tmp.getChildFile ("prova.settings"), PropertiesFile::Options());
            props.setValue ("apoFolder", sets.getFullPathName());
            {
                SimpleWindow w ("Importa da Equalizer APO", new ApoImportPanel (*mc, &props), [] {});
                if (auto* lb = find<ListBox> (w)) { lb->selectRow (1); lb->getProperties().set ("bq.hoverRow", 3); }
                window (w, "apo");
            }
        }
        // messaggi e richieste
        mc->dirty = true;
        mc->confirmDiscard ([] {});  pump (300); shotModal ("msg_non_salvate");
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Salva", "Impossibile salvare il file."); pump (300); shotModal ("msg_errore_breve");
        mc->showWarnings ("Alcuni plugin non sono stati caricati", { "Voce: Compressore di prova (file non trovato)", "Chitarra: Riverbero di prova con un nome lungo (il plugin non risponde)",
                          "Master: Limitatore di prova (versione non compatibile)", "Coro: Equalizzatore di prova (file non trovato)" }); pump (300); shotModal ("msg_elenco");
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Diagnosi audio",
            "Registrazione di 20 secondi della traccia \"Voce\" avviata: canta o parla come al solito.\nAlla fine trovi la cartella \"Diagnosi BACKQUALIZER\" sul Desktop."); pump (300); shotModal ("msg_info");
        askPresetName ("Rinomina preset", "Voce chiara", [] (const String&) {}); pump (300); shotModal ("preset_nome");

        // menu
        mc->showProjectMenu ({ 300, 200 });              shotModal ("menu_progetto", 2);
        mc->showPresetMenu();                            shotModal ("menu_preset", 1);
        mc->showChainPresetMenu (track, row);            shotModal ("menu_catena", 2);
        mc->showZoomMenu();                              shotModal ("menu_zoom", 3);
        row.showTrackMenu();                             shotModal ("menu_traccia", 1);
        mc->showSourceMenu ({ 300, 200, 100, 30 });      shotModal ("menu_sorgente", 2);
        row.inBox.showPopup();                           shotModal ("menu_ingresso", 1);
        row.presetBox.showPopup();                       shotModal ("menu_preset_traccia", 1);
        if (! track.plugins.empty()) { mc->showSlotMenu (track, *track.plugins.front(), row); shotModal ("menu_effetto", 1); }
        for (int i = 0; i < 6; ++i)
        {
            PluginDescription p; p.name = p.descriptiveName = "Plugin " + String (i + 1); p.pluginFormatName = "VST3"; p.manufacturerName = i < 3 ? "Produttore di prova" : "Altro produttore";
            p.fileOrIdentifier = "C:\\Prova\\" + p.name; p.uniqueId = i + 1; mc->knownPlugins.addType (p);
        }
        mc->showAddPluginMenu (track, row);              shotModal ("menu_aggiungi", 18 + 1, true);
        mc->knownPlugins.clear();
        mc->engine.overloads = 3; mc->showLatencyPanel(); shotModal ("menu_latenza", 1);

        // suggerimento
        {
            RoundTooltipWindow tip (mc, 100000);
            tip.displayTip (mc->localPointToGlobal (Point<int> (400, 300)), "Blocca l'interfaccia per il live (Ctrl+L): restano solo mute, solo, volume e preset,\ncosi' niente si cambia per sbaglio.");
            shot (tip, "suggerimento");
            UiSelfTest::save (sc, dir.getChildFile ("suggerimento_contesto.png"));
        }
        // finestra di un effetto integrato e di un plugin senza interfaccia propria
        for (int k : { 0, 5 })
        {
            PluginSlot s;
            s.description = AuditionFx::describe (AuditionFx::infos()[(size_t) k]);
            s.instance = AuditionFx::create (s.description);
            s.instance->setRateAndBufferSizeDetails (48000.0, 480); s.instance->prepareToPlay (48000.0, 480);
            PluginWindow w (s, s.description.name + "  -  Voce", [] (PluginWindow*) {});
            window (w, "effetto" + String (k));
            if (auto* f = dynamic_cast<ScaledContent*> (w.getContentComponent()))
                log << "  progetto dell'editor " << f->getContent()->getWidth() << "x" << f->getContent()->getHeight() << ", contenuto " << f->getWidth() << "x" << f->getHeight() << "\n";
        }
        genericEditor();
        dir.getChildFile ("finestre.txt").replaceWithText (log);
        tmp.deleteRecursively();
    }

    void genericEditor()
    {
        auto inst = AuditionFx::create (AuditionFx::describe (AuditionFx::infos()[1]));
        inst->prepareToPlay (48000.0, 480);
        SimpleWindow w ("Plugin senza interfaccia  -  Voce", makeGenericEditor (*inst), [] {});
        window (w, "plugin_generico");
    }
};
